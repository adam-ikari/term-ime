#pragma once

#include "terminal/pty.hpp"
#include "terminal/screen.hpp"
#include "terminal/parser.hpp"
#include "ime/rime_engine.hpp"
#include "ime/language.hpp"
#include "ui/renderer.hpp"
#include "ui/settings.hpp"
#include "input_processor.hpp"
#include "config.hpp"
#include "util/utf8.hpp"

#include <memory>
#include <string>
#include <atomic>

class EventLoop;
// Application state
class App {
   public:
    App();
    ~App();

    // Initialize application with config. `event_loop` (owned by main()) is
    // used to arm the orphaned-ESC timeout timer; may be null to disable it.
    bool init(const AppConfig& config, EventLoop* event_loop = nullptr);

    // Handle PTY data
    void on_pty_data(const char* data, size_t len);

    // Handle keyboard data
    void on_keyboard_data(const char* data, size_t len);

    // Handle window resize signal
    void on_resize(int signum);

    // Handle quit signal / request
    void on_quit(int signum);

    // True after on_quit() was called (e.g. Ctrl+A+Ctrl+C) — the caller should
    // stop the event loop.
    bool quit_requested() const { return !initialized_; }

    // Render current state
    void render();

    // Get PTY fd for event loop
    int pty_fd() const;

    // Get TTY fd for event loop
    int tty_fd() const;

    // Switch language
    bool switch_language(const std::string& lang_id);

    // Switch UI language
    void switch_ui_language(const std::string& lang_code);

    // Get available UI languages
    static std::vector<std::pair<std::string, std::string>> available_ui_languages();

    // Toggle settings panel
    void toggle_settings();

   private:
    // Outcome of a Ctrl+A chord (Ctrl+A S settings, Ctrl+A Ctrl+C quit).
    enum class ChordResult { Ignored, Handled, Quit };
    ChordResult handle_app_chord(char second_key);

    Renderer renderer_;
    Pty pty_;
    std::unique_ptr<Screen> screen_;
    std::unique_ptr<Parser> parser_;
    std::unique_ptr<RimeIme> ime_;
    LanguageManager language_manager_;
    InputProcessor input_processor_;
    AppConfig config_;
    bool initialized_ = false;
    bool need_render_ = false;
    ui::SettingsState settings_state_;  // Settings panel state
    // EventLoop owned by main(); used to arm/clear the lone-ESC timeout timer.
    EventLoop* event_loop_ = nullptr;
    // Pending lone-ESC timeout timer id; 0 = none armed.
    uint64_t esc_timer_id_ = 0;
    // Candidate bar windowing. rime hands back one page of candidates (see
    // menu/page_size in the schema); the bar can only show
    // ui::FitCandidateBar().count of them on a narrow terminal, so the visible
    // slice is shifted by this offset. Digit keys select inside the visible
    // slice; '.'/',' shift by one slice and page through rime once the slice
    // reaches the end of the page.
    size_t candidate_window_ = 0;
    int candidate_slots_ = 0;         // candidates the last draw really showed
    std::string candidate_page_sig_;  // detects a new rime page / composition

    // Input bytes collected during one on_keyboard_data() batch, handed to the
    // pty as a single write() when the batch ends. A paste arrives as one batch
    // of kilobytes, and writing it byte by byte cost one write() syscall per
    // byte plus a fresh copy of the unsent queue each time (65536-byte paste:
    // 65652 master writes, against 20 once batched).
    std::vector<uint8_t> tx_batch_;
    // The single way bytes reach the child: append to the batch being assembled.
    // Order is preserved by the append itself; flush_tx_batch() writes it out.
    void queue_for_shell(const std::vector<uint8_t>& bytes);
    // Drains Parser replies (CPR/DSR) into the child's pty, immediately.
    void answer_parser_queries();
    void flush_tx_batch();
    void write_to_pty(const std::vector<uint8_t>& bytes);
    void on_language_change(const LanguageConfig& lang);
    // IME context snapshot. The PTY-output path repaints the status bar far more
    // often than the user types, and shell output cannot change the IME context,
    // so it reuses this instead of issuing three separate rime queries per
    // chunk (defect 17).
    struct ImeSnapshot {
        std::string mode;
        std::string buffer;
        std::vector<Candidate> candidates;
        // Engine-level paging (see ImeMenuPaging): whether ',' / '.' can reach
        // another rime page beyond the candidate list in hand.
        bool page_prev = false;
        bool page_next = false;
    };
    ImeSnapshot ime_snapshot_;
    void refresh_ime_snapshot();
    void render_candidates_bar();
    // Send one byte to librime and forward whatever it committed. Returns false
    // when rime declined the key (caller decides: forward to the PTY or drop).
    bool ime_feed(char ch);
    // Queue IME-committed text (UTF-32) for the child process. Single place where
    // the UTF-32 -> UTF-8 conversion happens.
    void queue_committed(const std::u32string& text);
    // What became of one keypress during IME dispatch.
    //
    // Making this an explicit enum is the point: every input-swallowing bug
    // fixed so far came from a branch that quietly `continue`d, so the outcome
    // was invisible at the call site. Now every branch must name one of these,
    // and `grep KeyClaim::Drop` lists every place input is destroyed on purpose.
    enum class KeyClaim {
        Consumed,  // the IME or UI used it; nothing left to forward
        Forward,   // not ours — the shell gets it
        Drop,      // deliberately discarded (see the punctuation branch)
    };
    // Dispatch one byte while a composition is up. Never renders: the caller
    // batches a single render per input batch.
    KeyClaim handle_composing_key(uint8_t byte);
    // Shift the visible candidate window by one group; rolls onto the previous /
    // next rime page when the window would run past the page edge.
    void advance_candidate_window(int direction);  // <0 previous, >0 next
    void on_settings_change(const std::string& key, const std::string& value);
    void on_settings_close();
    void render_settings_panel();
};