#pragma once

#include "screen.hpp"
#include <cstdint>
#include <string>

class Parser {
   public:
    Parser(Screen& screen);

    void feed(const uint8_t* data, size_t len);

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
    // Current SGR pen applied to every emitted character; updated by CSI 'm'.
    Pen pen_;
    // Cursor position captured by CSI 's' and restored by CSI 'u'.
    int saved_row_ = 0;
    int saved_col_ = 0;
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
