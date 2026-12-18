#pragma once

#include "screen.hpp"
#include <cstdint>
#include <string>

class Parser {
   public:
    Parser(Screen& screen);

    void feed(const uint8_t* data, size_t len);

    // Terminal replies the parser produced (CPR/DSR). The caller owns the
    // transport: App writes them to the child's pty, a test reads them back.
    std::string take_reply();
    // Origin mode (DECOM) arrives from the child stream (?6h/l). term-ime also
    // sets it on the OUTER terminal for a top bar; that is Renderer state and
    // is not echoed into this shadow model (the child's stream is the only
    // input here). In origin mode CUP is region-relative and clamped to it.
    bool origin_mode() const { return origin_mode_; }

   private:
    Screen& screen_;
    // Normal -> Escape -> CSI/OSCEsc; OSC covers every ESC-terminated string
    // control (OSC/DCS/SOS/PM/APC) whose body must never reach the grid.
    // Scs is the tail of a multi-byte charset-designation escape, whose final
    // byte is an ordinary character ('B', '0') and would otherwise be printed.
    enum class State { Normal, Escape, Scs, CSI, OSC, OSCEsc };
    State state_ = State::Normal;
    std::string csi_params_;
    bool csi_private_ = false;       // 0x3C-0x3F prefix seen ('?', '>', '!', '<')
    bool csi_intermediate_ = false;  // 0x20-0x2F intermediate byte seen
    // Tail of a UTF-8 sequence split across two feed() calls. Bounded by the
    // longest UTF-8 sequence (4 bytes) minus one.
    std::string pending_;
    // String-body state. Continuation bytes of a multi-byte UTF-8 character
    // can be 0x9C (东 is E4 B8 9C), which is also the 8-bit ST: while a
    // sequence is in progress those bytes are opaque body, not terminators.
    // BEL ends OSC only -- in DCS/SOS/PM/APC it is payload.
    int string_utf8_left_ = 0;
    char32_t string_utf8_cp_ = 0;
    bool string_bel_terminates_ = false;
    // Current SGR pen applied to every emitted character; updated by CSI 'm'.
    Pen pen_;
    // Cursor position captured by CSI 's' and restored by CSI 'u'.
    int saved_row_ = 0;
    int saved_col_ = 0;
    bool origin_mode_ = false;
    std::string reply_;
    // Cursor parked on the right margin by deferred auto-wrap: the wrap itself
    // happens when the next printable glyph arrives.
    bool wrap_pending_ = false;

    void handle_char(char c);
    void handle_csi(char c);
    // DECSET/DECRST private modes: alternate screen (47/1047/1048/1049).
    void handle_private_mode(bool set);
    void emit_char(char32_t ch);
    void apply_sgr();

    // Row below `row`, scrolling the screen when already on the last row.
    int next_row(int row);
};
