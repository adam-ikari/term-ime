#include "event_loop.hpp"
#include <spdlog/spdlog.h>
#include <unistd.h>
#include <cstring>

EventLoop::EventLoop() : loop_{} {
    uv_loop_init(&loop_);
}

EventLoop::~EventLoop() {
    stop();

    // uv_close() is asynchronous: libuv keeps accessing the handle memory until
    // its close callback has run, so ownership is released to libuv here. The
    // close callbacks delete the wrappers once the closes complete.
    for (auto& [id, timer] : timers_) {
        TimerHandle* raw = timer.release();
        uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), timer_close_cb);
    }
    timers_.clear();

    for (auto& [fd, io] : io_handles_) {
        IoHandle* raw = io.release();
        uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), io_close_cb);
    }
    io_handles_.clear();

    for (auto& [signum, sig] : signal_handles_) {
        SignalHandle* raw = sig.release();
        uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), signal_close_cb);
    }
    signal_handles_.clear();

    // Run until every close callback has fired (handles closed earlier at
    // runtime are drained here too), then the loop has no handles left.
    uv_run(&loop_, UV_RUN_DEFAULT);

    int rc = uv_loop_close(&loop_);
    if (rc != 0) {
        spdlog::error("uv_loop_close failed: {}", uv_strerror(rc));
    }
}

void EventLoop::run() {
    running_ = true;
    spdlog::debug("EventLoop started");
    uv_run(&loop_, UV_RUN_DEFAULT);
    running_ = false;
    spdlog::debug("EventLoop stopped");
}

void EventLoop::stop() {
    if (!running_)
        return;
    running_ = false;
    uv_stop(&loop_);
}

uint64_t EventLoop::set_timer(TimerCallback callback, uint64_t timeout_ms, bool repeat) {
    auto handle = std::make_unique<TimerHandle>();
    handle->callback = std::move(callback);
    handle->id = next_timer_id_++;
    handle->handle.data = handle.get();

    uv_timer_init(&loop_, &handle->handle);
    uv_timer_start(&handle->handle, timer_callback, timeout_ms, repeat ? timeout_ms : 0);

    uint64_t id = handle->id;
    timers_[id] = std::move(handle);
    return id;
}

void EventLoop::clear_timer(uint64_t timer_id) {
    auto it = timers_.find(timer_id);
    if (it == timers_.end())
        return;
    TimerHandle* raw = it->second.release();
    timers_.erase(it);
    uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), timer_close_cb);
}

bool EventLoop::watch_fd(int fd, IoCallback callback, bool readable) {
    // The map is keyed by fd, so a second watch would destroy the previous
    // wrapper while libuv still owns its handle and keep calling back into freed
    // memory. Re-registering means the caller forgot to unwatch: keep the
    // existing watch and refuse the new one.
    if (io_handles_.count(fd) != 0) {
        spdlog::error("watch_fd: fd {} is already watched, ignoring the new callback", fd);
        return false;
    }

    auto handle = std::make_unique<IoHandle>();
    handle->callback = std::move(callback);
    handle->fd = fd;
    handle->owner = this;
    handle->handle.data = handle.get();

    int init = uv_poll_init(&loop_, &handle->handle, fd);
    if (init != 0) {
        spdlog::error("watch_fd: uv_poll_init(fd {}) failed: {}", fd, uv_strerror(init));
        return false;
    }
    int events = readable ? UV_READABLE : UV_WRITABLE;
    int start = uv_poll_start(&handle->handle, events, io_callback);
    if (start != 0) {
        spdlog::error("watch_fd: uv_poll_start(fd {}) failed: {}", fd, uv_strerror(start));
        // The handle is initialised, so libuv must still be allowed to close it:
        // io_close_cb() frees the wrapper, which the unique_ptr may not do first.
        IoHandle* raw = handle.release();
        uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), io_close_cb);
        return false;
    }

    io_handles_[fd] = std::move(handle);
    return true;
}

void EventLoop::unwatch_fd(int fd) {
    auto it = io_handles_.find(fd);
    if (it == io_handles_.end())
        return;
    IoHandle* raw = it->second.release();
    io_handles_.erase(it);
    // uv_close() also stops the poll, so no further callbacks fire for this fd;
    // the wrapper stays alive until io_close_cb() runs.
    uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), io_close_cb);
}

bool EventLoop::watch_signal(int signum, SignalCallback callback) {
    // Same keyed-map hazard as watch_fd(): the old wrapper must not be freed
    // while libuv still owns the signal handle.
    if (signal_handles_.count(signum) != 0) {
        spdlog::error("watch_signal: signal {} is already watched, ignoring the new callback", signum);
        return false;
    }

    auto handle = std::make_unique<SignalHandle>();
    handle->callback = std::move(callback);
    handle->signum = signum;
    handle->handle.data = handle.get();

    int init = uv_signal_init(&loop_, &handle->handle);
    if (init != 0) {
        spdlog::error("watch_signal: uv_signal_init({}) failed: {}", signum, uv_strerror(init));
        return false;
    }
    int start = uv_signal_start(&handle->handle, signal_callback, signum);
    if (start != 0) {
        spdlog::error("watch_signal: uv_signal_start({}) failed: {}", signum, uv_strerror(start));
        SignalHandle* raw = handle.release();  // signal_close_cb() frees it
        uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), signal_close_cb);
        return false;
    }

    signal_handles_[signum] = std::move(handle);
    return true;
}

void EventLoop::unwatch_signal(int signum) {
    auto it = signal_handles_.find(signum);
    if (it == signal_handles_.end())
        return;
    SignalHandle* raw = it->second.release();
    signal_handles_.erase(it);
    uv_close(reinterpret_cast<uv_handle_t*>(&raw->handle), signal_close_cb);
}

// Static callbacks
void EventLoop::timer_callback(uv_timer_t* handle) {
    auto* timer = static_cast<TimerHandle*>(handle->data);
    if (timer && timer->callback) {
        timer->callback();
    }
}

void EventLoop::io_callback(uv_poll_t* handle, int status, int /*events*/) {
    auto* io = static_cast<IoHandle*>(handle->data);
    if (!io || !io->callback)
        return;

    // An EOF/errored fd stays "readable" forever, so polling it again would make
    // uv_run() spin at 100% CPU. Drop the watch, then notify the owner (which may
    // stop the loop); the wrapper outlives this callback via the close callback.
    if (status < 0) {
        spdlog::warn("Poll error on fd {}: {}", io->fd, uv_strerror(status));
    } else {
        // Read available data
        char buf[4096];
        ssize_t n = read(io->fd, buf, sizeof(buf));
        if (n > 0) {
            io->callback(buf, n);
            return;
        }
        if (n == 0) {
            spdlog::info("EOF on fd {}", io->fd);
        } else if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return;  // spurious wakeup, keep watching
        } else {
            spdlog::warn("Read error on fd {}: {}", io->fd, strerror(errno));
        }
    }

    const int fd = io->fd;
    IoCallback callback = io->callback;
    io->owner->unwatch_fd(fd);
    callback(nullptr, 0);
}

void EventLoop::signal_callback(uv_signal_t* handle, int signum) {
    auto* sig = static_cast<SignalHandle*>(handle->data);
    if (sig && sig->callback) {
        sig->callback(signum);
    }
}

// Close callbacks: libuv has finished with the handle here, so the wrapper
// released by its owner can be freed. `data` still points at the wrapper.
void EventLoop::timer_close_cb(uv_handle_t* handle) {
    delete static_cast<TimerHandle*>(handle->data);
}

void EventLoop::io_close_cb(uv_handle_t* handle) {
    delete static_cast<IoHandle*>(handle->data);
}

void EventLoop::signal_close_cb(uv_handle_t* handle) {
    delete static_cast<SignalHandle*>(handle->data);
}