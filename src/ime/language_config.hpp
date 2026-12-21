#pragma once

#include <nlohmann/json.hpp>
#include <string>

using json = nlohmann::json;

// A language term-ime can switch to. Lives here rather than in core/config.hpp
// so the reusable engine layer (term-ime-lib) owns its own input type and does
// not include the frontend's config header.
struct LanguageConfig {
    std::string id;       // Language identifier (zh-CN, ja, ko, etc.)
    std::string name;     // Display name
    std::string schema;   // librime schema id
    bool enabled = true;  // Whether this language is enabled

    json to_json() const;
    static LanguageConfig from_json(const json& j);
};
