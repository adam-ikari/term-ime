#include "renderer.hpp"
#include "../util/utf8.hpp"
#include "../util/i18n.hpp"
#include "jsx.hpp"
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>
#include <spdlog/spdlog.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iostream>

Renderer::Renderer() = default;

Renderer::~Renderer() {
    if (initialized_) {
        restore();
    }
}

void Renderer::init(bool bar_on_top) {
    bar_on_top_ = bar_on_top;
    tty_fd_ = STDIN_FILENO;

    // Check if we're running in a terminal that supports alternate screen.
    // If not (e.g., piped input, systemd service), we can't use raw mode
    // or alternate screen, so mark as uninitialized but don't fail.
    if (!isatty(tty_fd_)) {
        spdlog::warn("Not a TTY; alternate screen and raw mode unavailable");
        initialized_ = false;
        return;
    }

    // Save current terminal settings
    saved_termios_ = new termios;
    if (tcgetattr(tty_fd_, saved_termios_) < 0) {
        delete saved_termios_;
        saved_termios_ = nullptr;
        initialized_ = false;
        return;
    }

    // Switch to alternate screen buffer first
    // This preserves the original screen content
    printf("\033[?1049h");
    fflush(stdout);

    // Clear screen
    // ESC[2J = clear entire screen
    // ESC[H = move cursor to home
    printf("\033[2J\033[H");
    fflush(stdout);

    // Set raw mode:
    // - 关闭 ICANON (行缓冲) - 立即读取每个字符
    // - 关闭 ECHO - PTY 会回显，不需要本地回显
    // - 关闭 ISIG - 捕获 Ctrl+C 等信号
    termios raw = *saved_termios_;
    raw.c_lflag &= ~(ICANON | ECHO | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    if (tcsetattr(tty_fd_, TCSAFLUSH, &raw) < 0) {
        spdlog::error("Failed to enable raw mode: {}", strerror(errno));
        // Undo the alternate screen entered above; without raw mode the
        // terminal keeps echoing and line-buffering every key.
        printf("\033[?1049l");
        fflush(stdout);
        delete saved_termios_;
        saved_termios_ = nullptr;
        return;
    }

    // Shell output scrolls only inside the shell area and never overwrites the
    // bar, so the bar does not have to be repainted on every PTY byte (monkey
    // finding F4). A top bar additionally relies on origin mode so the child's
    // own 1-based addressing lands on rows 2..N. Resize handlers re-issue this.
    initialized_ = true;
    // Start from a known origin mode, whatever the outer terminal inherited.
    printf("\x1b[?6l");
    origin_mode_ = false;
    update_scroll_region();
    printf("\x1b[H");  // home within the shell area
    fflush(stdout);
}

void Renderer::update_scroll_region() {
    if (!initialized_)
        return;
    struct winsize ws;
    if (ioctl(tty_fd_, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 1) {
        apply_layout(ws.ws_row);
    }
    // The bar is laid out from the terminal width, so a resize must force the
    // next render_candidates() to repaint it. Without this the mode signature
    // still matches and the dedup skips the draw, leaving the bar rendered for
    // the previous width while the rest of the screen is redrawn.
    last_bar_sig_.clear();
    bar_skip_count_ = 0;
}

void Renderer::apply_layout(int term_rows) {
    const int top = bar_on_top_ ? 2 : 1;
    const int bottom = bar_on_top_ ? term_rows : term_rows - 1;
    printf("\x1b[%d;%dr", top, bottom);
    // Origin mode makes CUP/VPA relative to the top margin, which is what
    // keeps the child's row 1 on terminal row 2 (top bar). With a bottom bar
    // the origin is already row 1, so the mode stays off.
    set_origin_mode(bar_on_top_);
    fflush(stdout);
}

void Renderer::set_origin_mode(bool on) {
    if (origin_mode_ == on)
        return;
    printf("\x1b[?6%c", on ? 'h' : 'l');
    origin_mode_ = on;
}

void Renderer::set_bar_position(bool top) {
    if (bar_on_top_ == top)
        return;
    bar_on_top_ = top;
    if (!initialized_)
        return;
    update_scroll_region();
    cur_row_ = top ? 2 : 1;
}

void Renderer::restore() {
    if (!initialized_)
        return;

    // Clear screen
    printf("\033[2J\033[H");
    fflush(stdout);

    // Leave origin mode before resetting the margins (undo DECSTBM from init)
    printf("\x1b[?6l");
    origin_mode_ = false;
    printf("\x1b[r");
    fflush(stdout);

    // Switch back to main screen buffer
    // This restores the original terminal content
    printf("\033[?1049l");
    fflush(stdout);

    // Restore terminal settings
    if (saved_termios_) {
        tcsetattr(tty_fd_, TCSAFLUSH, saved_termios_);
        delete saved_termios_;
        saved_termios_ = nullptr;
    }

    initialized_ = false;
}

void Renderer::render(const Screen& /*screen*/) {
    // 直接转发 PTY 数据，不再重绘整个屏幕
}

void Renderer::forward_output(const char* data, size_t len) {
    // The child's output is forwarded verbatim, minus the sequences that would
    // retarget term-ime's OWN terminal state: alternate-screen switches, margin
    // and origin-mode changes, and full resets. term-ime owns the outer screen,
    // the scroll region and origin mode; a child running a full-screen program
    // must not take them over (its 1049l used to drop the outer terminal back to
    // the main screen). The shadow Parser still models the alt screen, so the
    // primary screen comes back on 1049l and App repaints it.
    //
    // The scan also tracks sequences that can erase/overwrite the bar: a
    // full/line erase, or a cursor move onto the bar row. Those only set
    // bar_dirty_ so render_candidates() repaints instead of skipping via the
    // dedup (which otherwise hides the bar for up to 16 PTY bytes).
    struct winsize ws;
    int last_row = 0;
    if (ioctl(tty_fd_, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) {
        last_row = ws.ws_row;
    }
    // Rows the shell owns, in terminal coordinates: 1..N-1 for a bottom bar,
    // 2..N for a top bar. cur_row_ tracks that same space.
    const int shell_bottom = bar_on_top_ ? last_row : last_row - 1;
    const int bar_row = bar_on_top_ ? 1 : last_row;
    // In origin mode a CUP row parameter is offset by the top margin.
    const int cup_offset = (bar_on_top_ && origin_mode_) ? 1 : 0;

    std::string scan;
    scan.reserve(pending_csi_.size() + len);
    scan += pending_csi_;
    scan.append(data, len);
    pending_csi_.clear();
    // Same idea as the input state machine's escape cap: a stream that never
    // terminates its CSI must not grow this buffer without bound.
    static constexpr size_t kMaxPendingCsi = 4096;
    auto hold_pending = [&](size_t from) {
        pending_csi_ = scan.substr(from);
        if (pending_csi_.size() > kMaxPendingCsi)
            pending_csi_.resize(kMaxPendingCsi);
    };

    // True when a DEC private mode list ("?1049" or "?25;1049") contains one.
    auto has_private_mode = [](const std::string& params, const char* mode) {
        if (params.empty() || params[0] != '?')
            return false;
        size_t start = 1;
        for (;;) {
            const size_t sep = params.find(';', start);
            const std::string field =
                params.substr(start, sep == std::string::npos ? std::string::npos : sep - start);
            if (field == mode)
                return true;
            if (sep == std::string::npos)
                return false;
            start = sep + 1;
        }
    };
    // First numeric parameter; missing or empty means the CSI default (1).
    auto nparam = [](const std::string& params) {
        int n = 0;
        bool any = false;
        for (char p : params) {
            if (p < '0' || p > '9')
                break;
            n = n * 10 + (p - '0');
            any = true;
        }
        return any ? n : 1;
    };

    std::string out;
    out.reserve(scan.size());
    size_t i = 0;
    while (i < scan.size()) {
        const uint8_t c = static_cast<uint8_t>(scan[i]);

        // Inside OSC/DCS/SOS/PM/APC: the body is opaque, so nothing in it is a
        // sequence to filter. Only the terminator ends it (BEL for OSC, ST for
        // the rest). Two subtleties, both verified against tmux:
        //  - a UTF-8 continuation byte can be 0x9C, the 8-bit ST, so a title
        //    character like 东 (E4 B8 9C) must not end the string;
        //  - ESC is not body: a real terminal ends the string there and starts
        //    a new escape sequence, so the bytes after it must be filtered too.
        if (in_string_) {
            const unsigned char b = c;
            if (string_utf8_left_ > 0) {
                if (b >= 0x80 && b <= 0xBF) {
                    string_utf8_cp_ = (string_utf8_cp_ << 6) | (b & 0x3F);
                    out.push_back(scan[i]);
                    if (--string_utf8_left_ == 0 && string_utf8_cp_ == 0x9C)
                        in_string_ = false;  // C2 9C: ST in its UTF-8 form
                    ++i;
                    continue;
                }
                string_utf8_left_ = 0;  // invalid continuation: resync on this byte
            }
            if (b >= 0xC2 && b <= 0xDF) {
                string_utf8_left_ = 1;
                string_utf8_cp_ = b & 0x1F;
            } else if (b >= 0xE0 && b <= 0xEF) {
                string_utf8_left_ = 2;
                string_utf8_cp_ = b & 0x0F;
            } else if (b >= 0xF0 && b <= 0xF4) {
                string_utf8_left_ = 3;
                string_utf8_cp_ = b & 0x07;
            } else if (b == 0x1b) {
                // ESC at the chunk end: wait for the byte that decides whether
                // it is ST (ESC '\') or a new sequence.
                if (i + 1 >= scan.size()) {
                    hold_pending(i);
                    break;
                }
                if (scan[i + 1] == '\\') {
                    out.append(scan, i, 2);
                    in_string_ = false;
                    i += 2;
                    continue;
                }
                // End the outer string explicitly (some terminals end it at
                // ESC, but not all), then rescan the ESC through the normal
                // path so a ?1049l after it is still dropped.
                out += "\x1b\\";
                in_string_ = false;
                continue;
            } else if ((b == '\x07' && string_bel_terminates_) || b == 0x9C) {
                out.push_back(scan[i]);
                in_string_ = false;
                ++i;
                continue;
            }
            out.push_back(scan[i]);
            ++i;
            continue;
        }

        // Normal-state UTF-8 continuation count, so a raw C1 introducer byte is
        // not confused with the continuation byte of a character.
        if (utf8_left_ > 0) {
            if (c >= 0x80 && c <= 0xBF) {
                out.push_back(scan[i]);
                --utf8_left_;
                ++i;
                continue;
            }
            utf8_left_ = 0;  // invalid continuation: resync on this byte
        }

        // Where a CSI starts and how long its introducer is: ESC '[' (2 bytes),
        // 8-bit C1 CSI 0x9B (1), or its UTF-8 form C2 9B (2). All three reach
        // the outer terminal as CSI, so all three must be filtered.
        size_t csi_start = std::string::npos;
        size_t csi_intro = 0;

        if (c != 0x1b) {
            // C1 controls, raw or UTF-8. The outer terminal decodes them, so
            // the filter must follow them too.
            if (c == 0xC2 && i + 1 >= scan.size()) {
                // A UTF-8 C1 introducer split across chunks: the next byte
                // decides between a string introducer and an ordinary C2 xx
                // character. Hold the lead byte (same buffer as a split CSI).
                hold_pending(i);
                break;
            }
            const uint8_t next_byte = i + 1 < scan.size() ? static_cast<uint8_t>(scan[i + 1]) : 0;
            if (c == 0xC2 && next_byte == 0x9B) {
                csi_start = i;  // UTF-8 form of C1 CSI
                csi_intro = 2;
            } else if (c == 0x9B) {
                csi_start = i;  // raw 8-bit C1 CSI
                csi_intro = 1;
            } else if (c == 0xC2 && (next_byte == 0x90 || next_byte == 0x98 || next_byte == 0x9D || next_byte == 0x9E ||
                                     next_byte == 0x9F)) {
                in_string_ = true;
                string_bel_terminates_ = (next_byte == 0x9D);
                string_utf8_left_ = 0;
                string_utf8_cp_ = 0;
                out.append(scan, i, 2);
                i += 2;
                continue;
            } else if (c == 0x90 || c == 0x98 || c == 0x9D || c == 0x9E || c == 0x9F) {
                in_string_ = true;
                string_bel_terminates_ = (c == 0x9D);
                string_utf8_left_ = 0;
                string_utf8_cp_ = 0;
                out.push_back(scan[i]);
                ++i;
                continue;
            } else {
                if (c >= 0xC2 && c <= 0xF4) {
                    utf8_left_ = (c <= 0xDF) ? 1 : (c <= 0xEF) ? 2 : 3;
                }
                out.push_back(scan[i]);
                if (c == '\n' && last_row > 0 && cur_row_ < shell_bottom) {
                    ++cur_row_;
                }
                ++i;
                continue;
            }
        }

        if (c == 0x1b) {
            // ESC needs its follower to decide anything.
            if (i + 1 >= scan.size()) {
                hold_pending(i);  // chunk ends on a lone ESC
                break;
            }
            const uint8_t next = static_cast<uint8_t>(scan[i + 1]);

            if (next != '[') {
                // String controls: pass the introducer, remember the body state.
                if (next == ']' || next == 'P' || next == 'X' || next == '^' || next == '_') {
                    in_string_ = true;
                    string_bel_terminates_ = (next == ']');
                    string_utf8_left_ = 0;
                    string_utf8_cp_ = 0;
                    out.append(scan, i, 2);
                    i += 2;
                    continue;
                }
                if (next == 'c') {
                    // RIS: a full reset of the child's terminal. It must not reset
                    // the outer one, so drop it (the child redraws after it).
                    i += 2;
                    continue;
                }
                // Any other ESC pair (charset designation, DECSC/DECRC, ...) passes.
                out.append(scan, i, 2);
                i += 2;
                continue;
            }
            csi_start = i;
            csi_intro = 2;
        }

        // CSI: parameters/intermediates, then a final byte.
        size_t k = csi_start + csi_intro;
        bool aborted = false;
        while (k < scan.size()) {
            const uint8_t p = static_cast<uint8_t>(scan[k]);
            if (p >= 0x40 && p <= 0x7e)
                break;  // final
            if (p >= 0x20 && p <= 0x3f) {
                ++k;  // parameter or intermediate
                continue;
            }
            aborted = true;  // control byte aborts the sequence
            break;
        }
        if (!aborted && k >= scan.size()) {
            hold_pending(csi_start);  // CSI not complete in this chunk
            break;
        }
        if (aborted) {
            // Malformed: forward the prefix, then handle the aborting byte as
            // ordinary input (the Parser does the same).
            out.append(scan, csi_start, k - csi_start);
            i = k;
            continue;
        }
        const std::string params(scan.data() + csi_start + csi_intro, k - (csi_start + csi_intro));
        const char final = scan[k];

        // Sequences the child may not impose on the outer terminal.
        const bool alt_buffer = has_private_mode(params, "47") || has_private_mode(params, "1047") ||
                                has_private_mode(params, "1049");
        const bool drop = final == 'r' || (final == 'p' && params == "!") ||
                          ((final == 'h' || final == 'l') &&
                           (alt_buffer || has_private_mode(params, "6") || has_private_mode(params, "69") ||
                            has_private_mode(params, "1048")));
        if (alt_buffer && final == 'l') {
            shell_restored_ = true;  // App repaints the restored primary screen
        }

        // Bar-clobber tracking.
        if ((final == 'J' && (params.empty() || params == "0" || params == "2" || params == "3")) ||
            (final == 'K' && (params.empty() || params == "0" || params == "2"))) {
            bar_dirty_ = true;
        } else if (params == "1" && (final == 'J' || final == 'K') && last_row > 0 && cur_row_ == bar_row) {
            bar_dirty_ = true;
        } else if ((final == 'H' || final == 'f') && last_row > 0) {
            cur_row_ = std::max(1, std::min(nparam(params) + cup_offset, last_row));
            if (cur_row_ == bar_row)
                bar_dirty_ = true;
        } else if ((final == 'A' || final == 'B') && last_row > 0) {
            const int n = nparam(params);
            cur_row_ = (final == 'A') ? (cur_row_ - n < 1 ? 1 : cur_row_ - n)
                                      : (cur_row_ + n > last_row ? last_row : cur_row_ + n);
            if (cur_row_ == bar_row)
                bar_dirty_ = true;
        }

        if (!drop)
            out.append(scan, csi_start, k - csi_start + 1);
        i = k + 1;
    }

    fwrite(out.data(), 1, out.size(), stdout);
    fflush(stdout);
}

void Renderer::redraw_shell(const Screen& screen) {
    if (!initialized_)
        return;
    struct winsize ws;
    if (ioctl(tty_fd_, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0) {
        ws.ws_row = 24;
        ws.ws_col = 80;
    }
    // The settings overlay resets the margins and may have left origin mode
    // off; the row addressing below is region-relative whenever the bar is on
    // top, so re-assert the whole layout first.
    if (ws.ws_row > 1)
        apply_layout(ws.ws_row);
    else
        set_origin_mode(bar_on_top_);
    // Clear the scroll region (the shell area), repaint each cell from the
    // Screen grid, then move the cursor to where the Screen thinks it is. The
    // bar is repainted separately by render_candidates().
    printf("\x1b[H");  // home within the shell region
    printf("\x1b[2J");  // clear (scroll region is set, but 2J clears whole screen)
    // The 2J above also wiped the status-bar row (the bar is not part of the
    // Screen grid). Invalidate the dedup signature here, or the next
    // render_candidates() call is skipped and the bar stays blank after the
    // settings panel closes.
    last_bar_sig_.clear();
    bar_skip_count_ = 0;
    int rows = std::min(screen.rows(), static_cast<int>(ws.ws_row) - 1);
    int cols = std::min(screen.cols(), static_cast<int>(ws.ws_col));
    // Rendered attributes of one cell: everything that maps to an SGR sequence.
    // Extended colors join the 16-color fields so "same color, same SGR head".
    struct Attr {
        uint8_t fg = 7;
        uint8_t bg = 0;
        bool bright = false;
        bool bg_bright = false;
        bool reverse = false;
        bool italic = false;
        bool underline = false;
        bool fg_extended = false;
        bool bg_extended = false;
        bool fg_truecolor = false;
        bool bg_truecolor = false;
        uint8_t fg_index = 0;
        uint8_t bg_index = 0;
        Rgb fg_rgb{0, 0, 0};
        Rgb bg_rgb{0, 0, 0};
        bool operator==(const Attr& o) const {
            return fg == o.fg && bg == o.bg && bright == o.bright && bg_bright == o.bg_bright && reverse == o.reverse &&
                   italic == o.italic && underline == o.underline && fg_extended == o.fg_extended &&
                   bg_extended == o.bg_extended && fg_truecolor == o.fg_truecolor && bg_truecolor == o.bg_truecolor &&
                   fg_index == o.fg_index && bg_index == o.bg_index && fg_rgb.r == o.fg_rgb.r && fg_rgb.g == o.fg_rgb.g &&
                   fg_rgb.b == o.fg_rgb.b && bg_rgb.r == o.bg_rgb.r && bg_rgb.g == o.bg_rgb.g && bg_rgb.b == o.bg_rgb.b;
        }
    };
    const Attr kDefault{};
    // Full SGR select for an attribute set (16-color, 256-color and truecolor).
    auto sgr_for = [](const Attr& a) {
        std::string s = "\x1b[";
        bool first = true;
        auto add = [&](int code) {
            if (!first)
                s += ';';
            first = false;
            s += std::to_string(code);
        };
        if (a.italic)
            add(3);
        if (a.underline)
            add(4);
        if (a.reverse)
            add(7);
        if (a.fg_extended) {
            if (a.fg_truecolor) {
                add(38);
                add(2);
                add(a.fg_rgb.r);
                add(a.fg_rgb.g);
                add(a.fg_rgb.b);
            } else {
                add(38);
                add(5);
                add(a.fg_index);
            }
        } else {
            add(a.bright ? 90 + a.fg : 30 + a.fg);
        }
        if (a.bg_extended) {
            if (a.bg_truecolor) {
                add(48);
                add(2);
                add(a.bg_rgb.r);
                add(a.bg_rgb.g);
                add(a.bg_rgb.b);
            } else {
                add(48);
                add(5);
                add(a.bg_index);
            }
        } else {
            add(a.bg_bright ? 100 + a.bg : 40 + a.bg);
        }
        s += 'm';
        return s;
    };
    for (int r = 0; r < rows; ++r) {
        std::string line;
        line.reserve(cols + 16);
        line += "\x1b[";
        line += std::to_string(r + 1);
        line += ";1H";
        line += "\x1b[0m";  // start each row at the default pen
        Attr cur = kDefault;
        for (int c = 0; c < cols; ++c) {
            Cell cell = screen.get(r, c);
            Attr a{cell.fg,          cell.bg,           cell.bright,      cell.bg_bright,    cell.reverse,
                   cell.italic,      cell.underline,    cell.fg_extended, cell.bg_extended,  cell.fg_truecolor,
                   cell.bg_truecolor, cell.fg_index,    cell.bg_index,    cell.fg_rgb,       cell.bg_rgb};
            if (!(a == cur)) {
                // Consecutive cells sharing attributes emit one SGR head only.
                line += (a == kDefault) ? std::string("\x1b[0m") : sgr_for(a);
                cur = a;
            }
            if (cell.ch == 0) {
                line.push_back(' ');
            } else {
                line += utf8::encode(cell.ch);
                // A wide glyph spans two grid columns: the left half carries the
                // character (wide=true), the right half is ch==0 && wide=true.
                // Skip the right half so the glyph is not followed by a stray
                // space (which would misalign everything after it).
                if (cell.wide)
                    ++c;
            }
        }
        line += "\x1b[0m";  // never let a row's color bleed past its end
        fwrite(line.data(), 1, line.size(), stdout);
    }
    // Move the shell cursor back to where the Screen thinks it is (clamped to
    // the scroll region), so resumed shell output continues from the right spot.
    int cr = std::min(screen.cursor_row(), rows - 1);
    int cc = std::min(screen.cursor_col(), cols - 1);
    if (cr < 0)
        cr = 0;
    if (cc < 0)
        cc = 0;
    // Region-relative addressing: row 1 is the first shell row in both layouts
    // (in origin mode that is terminal row 2). cur_row_ tracks terminal rows.
    printf("\x1b[%d;%dH", cr + 1, cc + 1);
    cur_row_ = (bar_on_top_ ? 2 : 1) + cr;
    // Re-show the cursor: a fullscreen overlay (or forwarded shell sequence)
    // may have sent ?25l, and without this the cursor stays invisible after
    // the repaint.
    printf("\x1b[?25h");
    fflush(stdout);
}

void Renderer::render_element(const ui::Element& element) {
    struct winsize ws;
    if (ioctl(tty_fd_, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0) {
        ws.ws_row = 24;
        ws.ws_col = 80;
    }

    // 创建 FTXUI Screen 并渲染
    auto ftxui_screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(ws.ws_col), ftxui::Dimension::Fixed(1));
    ftxui::Render(ftxui_screen, element);

    std::string output = ftxui_screen.ToString();

    if (bar_on_top_) {
        // Row 1 is outside the scrolling region, where CUP cannot reach while
        // origin mode is on. Leave it for the draw, then restore the shell
        // cursor and the mode (DECSC/DECRC carry both).
        printf("\x1b" "7");  // DECSC
        set_origin_mode(false);
        printf("\x1b[1;1H\x1b[2K");
        fwrite(output.c_str(), 1, output.size(), stdout);
        set_origin_mode(true);
        printf("\x1b" "8");  // DECRC
        fflush(stdout);
        return;
    }

    // 保存当前光标位置
    printf("\x1b[s");

    // 移动到最后一行
    printf("\x1b[%d;1H", ws.ws_row);

    // 清除该行
    printf("\x1b[2K");

    // 输出 FTXUI 渲染结果
    fwrite(output.c_str(), 1, output.size(), stdout);

    // 恢复光标位置
    printf("\x1b[u");
    fflush(stdout);
}

void Renderer::render_candidates(const std::vector<Candidate>& candidates, size_t selected, const std::string& buffer,
                                 const std::string& mode, int max_items, bool page_prev, bool page_next,
                                 bool show_mode_indicator) {
    // Get terminal width
    struct winsize ws;
    if (ioctl(tty_fd_, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0) {
        ws.ws_row = 24;
        ws.ws_col = 80;
    }

    // Dedup: when the IME is inactive (no candidates, empty buffer) the status
    // bar content is fully determined by mode, which rarely changes. Shell
    // output drives render_candidates_bar() on every PTY byte, so without dedup
    // a high-frequency shell echo (e.g. zle per-char echo, or a forwarded
    // escape sequence) repaints the whole bar N times (monkey finding F4).
    // Skip identical repaints, but force one every BAR_FORCE_REDRAW_EVERY calls
    // so a shell `clear` (which wipes the bar) is recovered shortly.
    bool ime_active = !candidates.empty() || !buffer.empty();
    if (!ime_active) {
        // If the shell just emitted a sequence that erased the bar, force a
        // repaint now regardless of the dedup signature (see forward_output).
        bool force = bar_dirty_;
        bar_dirty_ = false;
        // The indicator flag is part of the content: hiding it must repaint
        // even when the mode itself did not change.
        std::string sig = (show_mode_indicator ? "1" : "0") + mode;
        if (!force && sig == last_bar_sig_ && bar_skip_count_ < BAR_FORCE_REDRAW_EVERY) {
            ++bar_skip_count_;
            return;
        }
        last_bar_sig_ = sig;
        bar_skip_count_ = 0;
    } else {
        // IME active: always repaint (candidate bar changes), and invalidate the
        // inactive signature so the next inactive state forces a fresh draw.
        // Also consume any pending bar_dirty_ (the repaint below restores the
        // bar) so it does not linger and force a redundant draw later.
        last_bar_sig_.clear();
        bar_skip_count_ = 0;
        bar_dirty_ = false;
    }

    // 使用 JSX 风格组件构建 UI
    auto element = ui::MainBar({.mode = mode,
                                .lang_name = "",  // Not used in current design
                                .candidates = candidates,
                                .selected = selected,
                                .buffer = buffer,
                                .term_width = static_cast<int>(ws.ws_col),
                                .max_items = max_items,
                                .page_prev = page_prev,
                                .page_next = page_next,
                                .show_mode_indicator = show_mode_indicator});

    render_element(element);
}

int Renderer::get_tty_fd() const {
    return tty_fd_;
}

void Renderer::render_settings(ui::SettingsState& state) {
    struct winsize ws;
    if (ioctl(tty_fd_, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0) {
        ws.ws_row = 24;
        ws.ws_col = 80;
    }

    // Create FTXUI Screen for full screen
    auto ftxui_screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(ws.ws_col), ftxui::Dimension::Fixed(ws.ws_row));

    // Render settings panel
    auto element = ui::SettingsPanel(state);
    ftxui::Render(ftxui_screen, element);

    // The overlay covers the whole terminal; with a top bar origin mode has to
    // be off so ESC[H is the real home and the panel is not shifted down a row.
    set_origin_mode(false);
    // The panel owns every row, so the shell's scroll region must not clip it:
    // the frame is exactly full height on a 20-row terminal, and the line feed
    // after its last-but-one row scrolled the top border away. redraw_shell
    // re-asserts the region when the panel closes.
    printf("\x1b[r");
    // Clear screen and render
    printf("\x1b[2J\x1b[H");
    std::string output = ftxui_screen.ToString();
    fwrite(output.c_str(), 1, output.size(), stdout);
    fflush(stdout);
}