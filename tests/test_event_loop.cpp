#include "core/event_loop.hpp"
#include <gtest/gtest.h>
#include <spdlog/spdlog.h>
#include <csignal>
#include <cstdio>
#include <unistd.h>

// Registering a watcher can fail, and every failure here is one the app would
// otherwise never notice: a refused watch is an fd or a signal whose events stop
// arriving, which looks like a hung program rather than an error. The refusals
// are reported through spdlog at error level, so the fixture keeps the expected
// noise out of the test log.

class EventLoopWatchTest : public ::testing::Test {
   protected:
    void SetUp() override {
        saved_level_ = spdlog::get_level();
        spdlog::set_level(spdlog::level::off);
    }
    void TearDown() override { spdlog::set_level(saved_level_); }
    spdlog::level::level_enum saved_level_;
};

namespace {
void noop_io(const char*, size_t) {}
}  // namespace

TEST_F(EventLoopWatchTest, FirstWatchSucceedsAndDuplicateIsRefused) {
    EventLoop loop;
    int fds[2];
    ASSERT_EQ(pipe(fds), 0);

    EXPECT_TRUE(loop.watch_fd(fds[0], noop_io));
    EXPECT_FALSE(loop.watch_fd(fds[0], noop_io));  // would drop the live handle
    EXPECT_TRUE(loop.watch_fd(fds[1], noop_io));   // a refusal must not poison others

    loop.unwatch_fd(fds[0]);
    EXPECT_TRUE(loop.watch_fd(fds[0], noop_io));  // re-registering after unwatch is legal
    close(fds[0]);
    close(fds[1]);
}

TEST_F(EventLoopWatchTest, UnusableFdIsRefusedRatherThanSilentlyIgnored) {
    EventLoop loop;
    EXPECT_FALSE(loop.watch_fd(-1, noop_io));

    // A regular file cannot be polled on Linux (epoll refuses it with EPERM),
    // so it is the real "unusable fd" case: watch_fd must say no instead of
    // pretending the events will arrive.
    FILE* file = tmpfile();
    ASSERT_NE(file, nullptr);
    EXPECT_FALSE(loop.watch_fd(fileno(file), noop_io, /*readable=*/false));
    fclose(file);

    // A pipe end is the usable case. This used to be STDERR_FILENO, which is
    // only pollable when stderr is a pipe or a terminal: redirecting the test
    // output to a file (`ctest > log 2>&1`, the ASan run) turned stderr into a
    // regular file and the test failed for the environment, not the code.
    int fds[2];
    ASSERT_EQ(pipe(fds), 0);
    EXPECT_TRUE(loop.watch_fd(fds[0], noop_io));
    loop.unwatch_fd(fds[0]);
    close(fds[0]);
    close(fds[1]);
}

TEST_F(EventLoopWatchTest, SignalWatchRefusesSecondRegistration) {
    EventLoop loop;
    EXPECT_TRUE(loop.watch_signal(SIGUSR1, [](int) {}));
    EXPECT_FALSE(loop.watch_signal(SIGUSR1, [](int) {}));
    loop.unwatch_signal(SIGUSR1);
    EXPECT_TRUE(loop.watch_signal(SIGUSR1, [](int) {}));
}

// Timer life cycle: uv_close() is asynchronous and the wrapper is freed by the
// close callback, so clearing a timer -- especially from inside its own
// callback, which is exactly what the orphaned-ESC timeout does -- is the kind
// of ownership bug only a sanitizer run catches.

TEST(EventLoopTimerTest, OneShotTimerFiresOnce) {
    EventLoop loop;
    int calls = 0;
    loop.set_timer(
        [&] {
            ++calls;
            loop.stop();
        },
        5, false);
    loop.run();
    EXPECT_EQ(calls, 1);
}

TEST(EventLoopTimerTest, RepeatTimerCanClearItselfFromItsCallback) {
    EventLoop loop;
    int calls = 0;
    uint64_t id = 0;
    id = loop.set_timer(
        [&] {
            if (++calls == 3) {
                loop.clear_timer(id);  // the orphaned-ESC timer's exact pattern
                loop.stop();
            }
        },
        2, true);
    loop.run();
    EXPECT_EQ(calls, 3);
}

TEST(EventLoopTimerTest, ClearedTimerNeverFires) {
    EventLoop loop;
    int calls = 0;
    const uint64_t id = loop.set_timer([&] { ++calls; }, 5, false);
    loop.clear_timer(id);
    loop.clear_timer(id);  // a fired/unknown id is a safe no-op
    loop.run();
    EXPECT_EQ(calls, 0);
}

TEST(EventLoopTimerTest, DestructorClosesAPendingLongTimerWithoutWaiting) {
    // A 60 s timer must not make the destructor wait for it: the handle is
    // closed and drained, not run to completion. A leaked wrapper is an ASan
    // leak report; a blocking wait would hang this test.
    {
        EventLoop loop;
        loop.set_timer([] {}, 60000, false);
    }
    SUCCEED();
}
