#include "child_output_filter.hpp"

namespace terminal {

bool HasPrivateMode(const std::string& params, const std::string& mode) {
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
}

int FirstParam(const std::string& params) {
    int n = 0;
    bool any = false;
    for (char p : params) {
        if (p < '0' || p > '9')
            break;
        n = n * 10 + (p - '0');
        any = true;
    }
    return any ? n : 1;
}

bool IsAltBufferSwitch(const std::string& params) {
    return HasPrivateMode(params, "47") || HasPrivateMode(params, "1047") || HasPrivateMode(params, "1049");
}

bool ChildCsiMustBeDropped(const std::string& params, char final) {
    return final == 'r' || (final == 'p' && params == "!") ||
           ((final == 'h' || final == 'l') &&
            (IsAltBufferSwitch(params) || HasPrivateMode(params, "6") || HasPrivateMode(params, "69") ||
             HasPrivateMode(params, "1048")));
}

}  // namespace terminal
