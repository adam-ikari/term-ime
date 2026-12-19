#pragma once

#include <cstdint>
#include <vector>

namespace key_classification {

// Bytes that librime's punctuator may map to a full-width form (see
// data/rime-data/default.yaml: punctuator.full_shape). Letters and digits are
// excluded: they belong to the speller/selector. This is only a cheap filter --
// rime is still the authority, and an unmapped byte is refused by the caller.
inline bool is_punct_key(char ch) {
    switch (ch) {
    case ',':
    case '.':
    case '<':
    case '>':
    case '/':
    case '?':
    case ';':
    case ':':
    case '\'':
    case '"':
    case '\\':
    case '|':
    case '`':
    case '~':
    case '!':
    case '@':
    case '#':
    case '%':
    case '$':
    case '^':
    case '&':
    case '*':
    case '(':
    case ')':
    case '-':
    case '_':
    case '+':
    case '=':
    case '[':
    case ']':
    case '{':
    case '}':
        return true;
    default:
        return false;
    }
}

// Which way a completed escape sequence pages the candidate list: -1 previous,
// +1 next, 0 not a paging key. Both ANSI (ESC [ …) and application (ESC O …)
// cursor mode are accepted, matching what the settings panel handles.
inline int sequence_paging_direction(const std::vector<uint8_t>& seq) {
    const bool csi = seq.size() >= 2 && seq[0] == 0x1b && (seq[1] == '[' || seq[1] == 'O');
    if (!csi)
        return 0;
    const char final = static_cast<char>(seq.back());
    if (seq.size() == 3) {
        switch (final) {
        case 'A':  // up
        case 'D':  // left
            return -1;
        case 'B':  // down
        case 'C':  // right
            return 1;
        default:
            return 0;
        }
    }
    if (seq.size() == 4 && seq[1] == '[' && seq[3] == '~') {
        if (seq[2] == '5')
            return -1;  // PageUp
        if (seq[2] == '6')
            return 1;  // PageDown
    }
    return 0;
}

}  // namespace key_classification
