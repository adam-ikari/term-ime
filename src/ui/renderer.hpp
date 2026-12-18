#pragma once

#include "../terminal/screen.hpp"
#include "../ime/engine.hpp"
#include "components.hpp"
#include "settings.hpp"
#include <string>

class Renderer {
   public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // bar_on_top: reserve row 1 for the bar (shell area rows 2..N) instead of
    // the last row (shell area rows 1..N-1).
    void init(bool bar_on_top = false);
    void restore();

    // Re-issue the scroll region (excludes the bar row). Call on resize.
    void update_scroll_region();

    // Move the bar between the last row and the first at runtime. The caller
    // repaints the shell afterwards (redraw_shell) and the bar (render).
    void set_bar_position(bool top);
    bool bar_on_top() const { return bar_on_top_; }

    // A child alternate-screen exit was filtered out of the forwarded stream.
    // The Parser has restored the primary screen by the time App checks this,
    // so App repaints it once and the flag clears.
    bool take_shell_restored() {
        const bool restored = shell_restored_;
        shell_restored_ = false;
        return restored;
    }

    void render(const Screen& screen);
    void forward_output(const char* data, size_t len);
    // Repaint the shell's Screen grid into the scroll region (rows 1..row-1).
    // Used to restore the shell view after a fullscreen overlay (settings panel)
    // is closed, since render(Screen) is a no-op and the overlay's ESC[2J left
    // the terminal showing stale settings residue.
    void redraw_shell(const Screen& screen);
    // max_items: upper bound on candidates drawn (the bar fits fewer on narrow
    // terminals; the caller passes its own fit so display and selection agree).
    // page_prev / page_next: the paging hint ('‹' / '›'), decided by the caller
    // — it alone knows whether a ',' / '.' would move the candidates at all.
    void render_candidates(const std::vector<Candidate>& candidates, size_t selected, const std::string& buffer,
                           const std::string& mode = "EN", int max_items = 9, bool page_prev = false,
                           bool page_next = false, bool show_mode_indicator = true);

    // Render settings panel
    void render_settings(ui::SettingsState& state);

    int get_tty_fd() const;
    bool is_initialized() const { return initialized_; }

   private:
    int tty_fd_ = -1;
    bool initialized_ = false;
    struct termios* saved_termios_ = nullptr;
    // Layout: which row the bar owns and whether origin mode (DECOM) is on.
    // With the bar on top the shell occupies rows 2..N and origin mode makes
    // the child's 1-based addressing map onto that region.
    bool bar_on_top_ = false;
    bool origin_mode_ = false;
    // Stream state carried across forward_output() chunks: an unterminated
    // OSC/DCS-style string, whether BEL terminates it (OSC only), and how many
    // continuation bytes of a UTF-8 title character are still expected (0x9C is
    // both a continuation byte and 8-bit ST -- 东 is E4 B8 9C).
    bool in_string_ = false;
    bool string_bel_terminates_ = false;
    int string_utf8_left_ = 0;
    char32_t string_utf8_cp_ = 0;
    // Normal-state UTF-8 continuation count. A raw C1 string introducer
    // (0x9D, ...) is also a valid continuation byte, so a single C1 byte only
    // opens a string when it stands alone rather than inside a character.
    int utf8_left_ = 0;
    bool shell_restored_ = false;

    // Signature of the last-rendered status bar (mode). When the IME is
    // inactive this stays stable, so the repeated render_candidates_bar() calls
    // driven by shell output can be skipped as a no-op (monkey finding F4).
    // Empty means "force next draw". A skip counter bounds how long we go
    // without repainting, so a shell `clear` (ESC[2J wipes the status bar) is
    // recovered within ~16 outputs.
    std::string last_bar_sig_;
    int bar_skip_count_ = 0;
    static constexpr int BAR_FORCE_REDRAW_EVERY = 16;
    // Set by forward_output() when the shell emits a sequence that can erase
    // the status bar (full clear / line erase / cursor onto the last row).
    // The dedup in render_candidates() checks this and forces a repaint, so the
    // bar is restored on the next frame instead of vanishing for up to 16 bytes
    // (EN-mode "status bar disappears" bug).
    bool bar_dirty_ = false;
    // Tracked shell cursor row (1-based), updated while scanning forwarded
    // bytes. The bar-dirty scan uses it to detect relative moves (CSI A/B) and
    // from-cursor erases (J=1 / K=1) that land on the status-bar row.
    int cur_row_ = 1;
    // Bytes cut off at the end of a forward_output() chunk, carried into the
    // next call: a CSI sequence (ESC [, optional parameters, no final byte), a
    // lone ESC inside a string, or a C2 lead byte whose follower decides
    // whether it is a C1 string introducer.
    std::string pending_csi_;

    void render_element(const ui::Element& element);
    // DECSTBM for the current bar position, plus origin mode when on top.
    void apply_layout(int term_rows);
    // Track and change DECOM; emits only on a real change.
    void set_origin_mode(bool on);
};