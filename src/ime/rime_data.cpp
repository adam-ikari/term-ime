#include "rime_data.hpp"
#include <filesystem>

// Kept in its own translation unit with no librime include: this is the one
// piece of the engine layer a frontend needs to locate the data, and the
// contract (marker decides the dir) is testable without pulling in librime.

std::string select_shared_data_dir(const std::string& configured, const std::vector<std::string>& candidates,
                                   const std::string& fallback) {
    if (!configured.empty()) {
        return configured;
    }

    namespace fs = std::filesystem;
    std::string first_existing;
    for (const auto& path : candidates) {
        if (path.empty()) {
            continue;
        }
        std::error_code ec;
        if (!fs::exists(path, ec) || !fs::is_directory(path, ec)) {
            continue;
        }
        if (fs::exists(fs::path(path) / kRimeDataMarker, ec)) {
            return path;
        }
        if (first_existing.empty()) {
            first_existing = path;
        }
    }
    return first_existing.empty() ? fallback : first_existing;
}
