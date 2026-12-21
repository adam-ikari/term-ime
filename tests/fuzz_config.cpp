// Deterministic fuzzer for AppConfig::load / save.
//
// config.json is user-edited, so every value can be anything. The contract
// (brain config-load-sanitization) is:
//
//   - load() never throws, whatever bytes are in the file
//   - a bad value for one key never discards the other keys
//   - the fields the program indexes with are sanitized: max_candidates in
//     [1,9], log_level in its enum, candidate_bar_position in {bottom,top}
//   - save() then load() round-trips every field the program reads
//
// The isolation check is the point: the original bug was a wrong-typed value
// making nlohmann throw and the whole file fall back to defaults.
//
//   ./fuzz-config [rounds] [seed-base]

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

#include <spdlog/spdlog.h>

#include "core/config.hpp"

namespace {

// xorshift64: deterministic across machines, no <random> distribution drift.
struct Rng {
    uint64_t s;
    uint64_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
    unsigned below(unsigned n) { return n ? static_cast<unsigned>(next() % n) : 0; }
};

int failures = 0;

void check(bool ok, const std::string& what, uint64_t seed) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s seed=%llu\n", what.c_str(),
                     static_cast<unsigned long long>(seed));
        ++failures;
    }
}

std::string temp_path() {
    return "/tmp/term-ime-fuzz-config-" + std::to_string(static_cast<long>(getpid())) + ".json";
}

void write_file(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

std::string random_string(Rng& rng) {
    static const char pool[] = "abcXYZ 019-_/.:;[]\\\"{},";
    std::string s;
    const unsigned n = rng.below(12);
    for (unsigned i = 0; i < n; ++i)
        s += pool[rng.below(sizeof(pool) - 1)];
    return s;
}

json random_value(Rng& rng, int depth = 0) {
    switch (rng.below(depth > 2 ? 5 : 8)) {
        case 0:
            return nullptr;
        case 1:
            return rng.below(2) != 0;
        case 2:
            return static_cast<int>(rng.next() % 200000) - 100000;
        case 3:
            return -1.5 + static_cast<double>(rng.below(1000)) / 100.0;
        case 4:
            return random_string(rng);
        case 5: {
            json a = json::array();
            const unsigned n = rng.below(4);
            for (unsigned i = 0; i < n; ++i)
                a.push_back(random_value(rng, depth + 1));
            return a;
        }
        case 6: {
            json o = json::object();
            const unsigned n = rng.below(4);
            for (unsigned i = 0; i < n; ++i)
                o[random_string(rng)] = random_value(rng, depth + 1);
            return o;
        }
        default:
            return json::object();
    }
}

// The fields the program actually reads, flattened for comparison. Names match
// the config key that drives them where there is one.
std::vector<std::pair<std::string, std::string>> fields(const AppConfig& c) {
    std::string fuzzy;
    for (const auto& g : c.fuzzy_groups)
        fuzzy += g + ",";
    return {
        {"shell", c.shell},
        {"languages", std::to_string(c.languages.size())},
        {"active_language", c.active_language},
        {"ui_language", c.ui_language},
        {"max_candidates", std::to_string(c.max_candidates)},
        {"fuzzy_groups", fuzzy},
        {"rime_shared_data_dir", c.rime_shared_data_dir},
        {"rime_user_data_dir", c.rime_user_data_dir},
        {"show_mode_indicator", c.show_mode_indicator ? "true" : "false"},
        {"candidate_bar_position", c.candidate_bar_position},
        {"log_level", c.log_level},
        {"log_file", c.log_file},
    };
}

// Which flattened field a config key is allowed to change. Anything else that
// moved means the bad value leaked into another setting -- the failure this
// test exists for.
std::string field_of(const std::string& key) {
    static const std::pair<const char*, const char*> map[] = {
        {"shell", "shell"},
        {"languages", "languages"},
        {"active_language", "active_language"},
        {"ui_language", "ui_language"},
        {"max_candidates", "max_candidates"},
        {"page_size", "max_candidates"},
        {"fuzzy_groups", "fuzzy_groups"},
        {"fuzzy_pinyin", "fuzzy_groups"},
        {"rime_shared_data_dir", "rime_shared_data_dir"},
        {"rime_user_data_dir", "rime_user_data_dir"},
        {"show_mode_indicator", "show_mode_indicator"},
        {"candidate_bar_position", "candidate_bar_position"},
        {"log_level", "log_level"},
        {"log_file", "log_file"},
    };
    for (const auto& [k, f] : map)
        if (key == k)
            return f;
    return "";
}

void check_invariants(const AppConfig& c, uint64_t seed) {
    check(c.max_candidates >= 1 && c.max_candidates <= 9, "max_candidates in [1,9]", seed);
    check(c.log_level == "debug" || c.log_level == "info" || c.log_level == "warn" ||
              c.log_level == "error",
          "log_level in enum", seed);
    check(c.candidate_bar_position == "bottom" || c.candidate_bar_position == "top",
          "candidate_bar_position in {bottom,top}", seed);
    check(!c.shell.empty(), "shell non-empty", seed);
    check(!c.languages.empty(), "languages non-empty", seed);
}

AppConfig load_text(const std::string& text) {
    const std::string path = temp_path();
    write_file(path, text);
    return AppConfig::load(path);
}

json base_config() {
    return json{
        {"shell", "/bin/sh"},
        {"languages",
         json::array({{{"id", "zh-Hans"}, {"name", "简体中文"}, {"schema", "luna_pinyin_simp"}, {"enabled", true}},
                      {{"id", "en"}, {"name", "English"}, {"schema", "luna_pinyin"}, {"enabled", true}}})},
        {"active_language", "zh-Hans"},
        {"ui_language", "en"},
        {"max_candidates", 3},
        {"fuzzy_groups", json::array({"n_l", "nose"})},
        {"rime_shared_data_dir", "/tmp/rs"},
        {"rime_user_data_dir", "/tmp/ru"},
        {"show_mode_indicator", false},
        {"candidate_bar_position", "top"},
        {"log_level", "warn"},
        {"log_file", "/tmp/term-ime-fuzz.log"},
    };
}

void run_round(uint64_t seed) {
    Rng rng{seed ? seed : 1};
    const auto base = fields(load_text(base_config().dump()));
    check_invariants(AppConfig::load(temp_path()), seed);

    // One key corrupted at a time: every other field must survive.
    const json base_json = base_config();
    std::vector<std::string> keys;
    for (const auto& [k, _] : base_json.items())
        keys.push_back(k);
    keys.push_back("page_size");
    keys.push_back("fuzzy_pinyin");
    keys.push_back("unknown_key");

    for (const auto& key : keys) {
        json j = base_config();
        j[key] = random_value(rng);
        const AppConfig got = load_text(j.dump());
        check_invariants(got, seed);

        const std::string allowed = field_of(key);
        const auto got_fields = fields(got);
        for (size_t i = 0; i < got_fields.size(); ++i) {
            if (got_fields[i] == base[i])
                continue;
            check(got_fields[i].first == allowed,
                  "bad '" + key + "' changed '" + got_fields[i].first + "'", seed);
        }
    }

    // save() -> load() keeps every field the program reads.
    const AppConfig first = load_text(base_config().dump());
    const std::string path = temp_path();
    check(first.save(path), "save succeeds", seed);
    const AppConfig second = AppConfig::load(path);
    check(fields(first) == fields(second), "save/load round-trip", seed);

    // Garbage bytes never throw and never leave the sanitized ranges.
    std::string garbage;
    const unsigned n = rng.below(64);
    for (unsigned i = 0; i < n; ++i)
        garbage += static_cast<char>(rng.next());
    const AppConfig fallback = load_text(garbage);
    check_invariants(fallback, seed);

    std::remove(temp_path().c_str());
}

}  // namespace

int main(int argc, char** argv) {
    spdlog::set_level(spdlog::level::off);  // load/save log every call
    const int rounds = argc > 1 ? std::atoi(argv[1]) : 200;
    const uint64_t base = argc > 2 ? static_cast<uint64_t>(std::strtoull(argv[2], nullptr, 10)) : 1;

    for (int i = 0; i < rounds; ++i) {
        run_round(base + static_cast<uint64_t>(i));
        if (failures)
            break;
    }

    if (failures) {
        std::fprintf(stderr, "fuzz-config: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("fuzz-config: %d rounds clean\n", rounds);
    return 0;
}
