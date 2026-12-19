#pragma once

#include <string>

namespace terminal {

// Decisions about the child's output stream that the Renderer applies while
// forwarding bytes to the outer terminal. Kept as free functions so the rules
// can be tested without a tty: the filter is the only thing standing between a
// fullscreen child and the terminal state term-ime owns.

// True when a DEC private-mode parameter list ("?1049", "?25;1049") contains
// `mode`. The list is matched field by field: "10490" is not "1049".
bool HasPrivateMode(const std::string& params, const std::string& mode);

// First numeric parameter; a missing or empty parameter means the CSI default 1.
int FirstParam(const std::string& params);

// True when the DEC private-mode list toggles the alternate buffer
// (47 / 1047 / 1049).
bool IsAltBufferSwitch(const std::string& params);

// True when the child's CSI must not reach the outer terminal: alternate-screen
// switches, origin mode, horizontal margins, scroll region and soft reset.
bool ChildCsiMustBeDropped(const std::string& params, char final);

}  // namespace terminal
