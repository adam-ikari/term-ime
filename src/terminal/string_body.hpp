#pragma once

#include <cstdint>

namespace terminal {

// Body scanner for the control strings (OSC/DCS/SOS/PM/APC), shared by the
// shadow Parser and the child-output filter so their termination rules cannot
// drift apart again. It is UTF-8 aware and follows real-terminal behaviour
// (verified against tmux):
//
//  - a continuation byte may be 0x9C, which is also 8-bit ST: 东 is E4 B8 9C,
//    so 0x9C only terminates when it is not inside a character;
//  - C2 9C is ST in its UTF-8 form;
//  - BEL terminates OSC only -- in DCS/SOS/PM/APC it is payload;
//  - ESC is not body: the terminal ends the string there and starts a new
//    escape sequence (the caller decides what to do with it).
class StringBody {
   public:
    enum class Event { Body, Terminated, Escape };

    // bel_terminates: true for OSC, false for the other string controls.
    void begin(bool bel_terminates) {
        utf8_left_ = 0;
        utf8_cp_ = 0;
        bel_terminates_ = bel_terminates;
    }

    // Feed one body byte. Terminated: the string is over (the byte itself is
    // the terminator and belongs to it). Escape: the byte is ESC and the caller
    // owns the next step.
    Event feed(uint8_t byte) {
        if (utf8_left_ > 0) {
            if (byte >= 0x80 && byte <= 0xBF) {
                utf8_cp_ = (utf8_cp_ << 6) | (byte & 0x3F);
                if (--utf8_left_ == 0 && utf8_cp_ == 0x9C)
                    return Event::Terminated;  // C2 9C
                return Event::Body;
            }
            utf8_left_ = 0;  // invalid continuation: resync on this byte
        }
        if (byte >= 0xC2 && byte <= 0xDF) {
            utf8_left_ = 1;
            utf8_cp_ = byte & 0x1F;
        } else if (byte >= 0xE0 && byte <= 0xEF) {
            utf8_left_ = 2;
            utf8_cp_ = byte & 0x0F;
        } else if (byte >= 0xF0 && byte <= 0xF4) {
            utf8_left_ = 3;
            utf8_cp_ = byte & 0x07;
        } else if (byte == 0x9C || (byte == 0x07 && bel_terminates_)) {
            return Event::Terminated;
        } else if (byte == 0x1B) {
            return Event::Escape;
        }
        return Event::Body;
    }

   private:
    int utf8_left_ = 0;
    char32_t utf8_cp_ = 0;
    bool bel_terminates_ = false;
};

}  // namespace terminal
