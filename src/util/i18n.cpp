#include "i18n.hpp"
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <fstream>
#include <spdlog/spdlog.h>

using json = nlohmann::json;

I18n::Lang I18n::current_lang_ = I18n::Lang::EN;
std::unordered_map<std::string, std::string> I18n::translations_;
std::filesystem::path I18n::translations_path_;

void I18n::init(Lang lang) {
    translations_path_ = get_default_translations_path();
    current_lang_ = lang;
    if (!load_translations(lang)) {
        load_default_translations(lang);
    }
    spdlog::info("I18n initialized with language: {} (path: {})", lang_code(lang), translations_path_.string());
}

void I18n::init(Lang lang, const std::string& translations_path) {
    translations_path_ = translations_path;
    current_lang_ = lang;
    if (!load_translations(lang)) {
        load_default_translations(lang);
        spdlog::warn("Failed to load translations from {}, using defaults", translations_path);
    }
    spdlog::info("I18n initialized with language: {}", lang_code(lang));
}

I18n::Lang I18n::current_lang() {
    return current_lang_;
}

void I18n::set_lang(Lang lang) {
    if (current_lang_ != lang) {
        current_lang_ = lang;
        if (!load_translations(lang)) {
            load_default_translations(lang);
        }
        spdlog::info("Language changed to: {}", lang_code(lang));
    }
}

std::string I18n::get(const std::string& key) {
    auto it = translations_.find(key);
    if (it != translations_.end()) {
        return it->second;
    }
    // Return key itself if not found (fallback)
    return key;
}

std::vector<std::pair<I18n::Lang, std::string>> I18n::available_languages() {
    return {{Lang::EN, "English"}, {Lang::ZH_CN, "简体中文"}};
}

std::string I18n::lang_code(Lang lang) {
    switch (lang) {
    case Lang::ZH_CN:
        return "zh-CN";
    default:
        return "en";
    }
}

I18n::Lang I18n::parse_lang(const std::string& code) {
    if (code == "zh-CN" || code == "zh-Hans")
        return Lang::ZH_CN;
    return Lang::EN;
}

std::filesystem::path I18n::get_default_translations_path() {
    // Search order mirrors RimeIme's rime-data resolution so a portable/prefix
    // install finds its own bundled files before any system-wide copy.
    std::vector<std::filesystem::path> search_paths;

    // 1. Alongside the executable: <bindir>/../share/term-ime/translations and
    //    <bindir>/data/translations. Resolved via /proc/self/exe, which is the
    //    only reliable way to locate a fully static binary's own directory
    //    (argv[0] may be a bare name resolved through PATH).
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        const auto bin_dir = exe.parent_path();
        search_paths.push_back(bin_dir / ".." / "share" / "term-ime" / "translations");
        search_paths.push_back(bin_dir / "data" / "translations");
    }

    // 2. User-local install (install.sh default prefix).
    if (const char* home = getenv("HOME"); home && *home) {
        search_paths.push_back(std::filesystem::path(home) / ".local" / "share" / "term-ime" / "translations");
    }

    // 3. System install paths.
    search_paths.push_back(std::filesystem::path("/usr/local/share/term-ime/translations"));
    search_paths.push_back(std::filesystem::path("/usr/share/term-ime/translations"));

    // 4. Last, not first: the working directory. A translated file is user
    //    visible content, so a directory the user merely happened to cd through
    //    must not outrank the installed resources. Developer runs from the build
    //    tree still land on it (cmake copies data/translations there).
    //    current_path() throws when the cwd has been deleted, and startup must
    //    not die over the last-resort entry: skip it when it cannot be read.
    std::error_code cwd_ec;
    const std::filesystem::path cwd = std::filesystem::current_path(cwd_ec);
    if (!cwd_ec) {
        search_paths.push_back(cwd / "data" / "translations");
    }

    // First path that actually holds a translation file wins: an empty
    // directory (e.g. a leftover install dir) must not shadow a real one.
    for (const auto& path : search_paths) {
        std::error_code exists_ec;
        if (std::filesystem::exists(path / "en.json", exists_ec) ||
            std::filesystem::exists(path / "zh-CN.json", exists_ec)) {
            spdlog::debug("Found translations path: {}", path.string());
            return path;
        }
    }

    // Return default (may not exist, will use fallback)
    return cwd_ec ? std::filesystem::path("data/translations") : cwd / "data" / "translations";
}

bool I18n::load_translations(Lang lang) {
    std::string filename = lang_code(lang) + ".json";
    std::filesystem::path file_path = translations_path_ / filename;

    std::error_code exists_ec;
    if (!std::filesystem::exists(file_path, exists_ec)) {
        spdlog::debug("Translation file not found: {}", file_path.string());
        return false;
    }

    try {
        std::ifstream file(file_path);
        json j;
        file >> j;

        // Built-in table first, then the file on top: an installed translations
        // file that predates a newer UI string must not make the panel print raw
        // key names. The file stays authoritative for every key it does carry.
        load_default_translations(lang);
        size_t applied = 0;
        for (auto& [key, value] : j.items()) {
            if (value.is_string()) {
                translations_[key] = value.get<std::string>();
                ++applied;
            }
        }
        if (applied == 0) {
            spdlog::warn("Translation file {} has no string entries", file_path.string());
            return false;
        }

        spdlog::info("Loaded {} translations from {}", applied, file_path.string());
        return true;
    } catch (const std::exception& e) {
        spdlog::error("Failed to load translations: {}", e.what());
        return false;
    }
}

void I18n::load_default_translations(Lang lang) {
    translations_.clear();

    // Minimal fallback translations
    switch (lang) {
    case Lang::ZH_CN:
        translations_ = {
            {"mode.chinese", "中文"},
            {"mode.english", "EN"},
            {"hint.toggle_mode", "切换"},
            {"hint.select", "选择"},
            {"hint.cancel", "取消"},
            {"status.pinyin", "拼音"},
            {"status.initializing", "初始化中…"},
            {"settings.title", "设置"},
            {"settings.close", "关闭"},
            {"settings.ui_language", "界面语言"},
            {"settings.input_language", "输入语言"},
            {"settings.max_candidates", "候选词数量"},
            {"settings.mode_indicator", "模式指示"},
            {"settings.bar_position", "候选栏位置"},
            {"settings.fuzzy.zh_z", "zh⇄z"},
            {"settings.fuzzy.n_l", "n⇄l"},
            {"settings.fuzzy.r", "r⇄l"},
            {"settings.fuzzy.hu_f", "hu⇄fu"},
            {"settings.fuzzy.nose", "an⇄ang"},
            {"settings.group.fuzzy", "模糊音"},
            {"settings.ui_language.desc", "面板和状态栏的文字语言"},
            {"settings.input_language.desc", "切换输入语言及其 rime schema"},
            {"settings.max_candidates.desc", "一屏显示几个候选"},
            {"settings.mode_indicator.desc", "状态栏显示 [拼]/[EN]"},
            {"settings.bar_position.desc", "候选栏放顶部还是底部"},
            {"settings.fuzzy.zh_z.desc", "不区分 zh/ch/sh 与 z/c/s"},
            {"settings.fuzzy.n_l.desc", "不区分 n 与 l"},
            {"settings.fuzzy.r.desc", "不区分 r 与 l、y"},
            {"settings.fuzzy.hu_f.desc", "不区分 h 与 f"},
            {"settings.fuzzy.nose.desc", "不区分 an/ang、en/eng、in/ing"},
            {"settings.close.desc", "回到 shell，改过的已经保存"},
            {"option.off", "关"},
            {"option.on", "开"},
            {"option.bottom", "底部"},
            {"option.top", "顶部"},
        };
        break;

    default:
        translations_ = {
            {"mode.chinese", "中文"},
            {"mode.english", "EN"},
            {"hint.toggle_mode", "Toggle"},
            {"hint.select", "Select"},
            {"hint.cancel", "Cancel"},
            {"status.pinyin", "Pinyin"},
            {"status.initializing", "Initializing…"},
            {"settings.title", "Settings"},
            {"settings.close", "Close"},
            {"settings.ui_language", "UI Language"},
            {"settings.input_language", "Input language"},
            {"settings.max_candidates", "Candidates"},
            {"settings.mode_indicator", "Mode indicator"},
            {"settings.bar_position", "Bar position"},
            {"settings.fuzzy.zh_z", "zh⇄z"},
            {"settings.fuzzy.n_l", "n⇄l"},
            {"settings.fuzzy.r", "r⇄l"},
            {"settings.fuzzy.hu_f", "hu⇄fu"},
            {"settings.fuzzy.nose", "an⇄ang"},
            {"settings.group.fuzzy", "Fuzzy pinyin"},
            {"settings.ui_language.desc", "Text language of the panel and status bar"},
            {"settings.input_language.desc", "Switches the input language and schema"},
            {"settings.max_candidates.desc", "How many candidates fit on one page"},
            {"settings.mode_indicator.desc", "Show [拼]/[EN] in the bar"},
            {"settings.bar_position.desc", "Candidate bar at the top or bottom"},
            {"settings.fuzzy.zh_z.desc", "Treats zh/ch/sh and z/c/s alike"},
            {"settings.fuzzy.n_l.desc", "Treats n and l alike"},
            {"settings.fuzzy.r.desc", "Treats r as l or y"},
            {"settings.fuzzy.hu_f.desc", "Treats h and f alike"},
            {"settings.fuzzy.nose.desc", "Treats -n and -ng alike"},
            {"settings.close.desc", "Back to the shell, changes saved"},
            {"option.off", "Off"},
            {"option.on", "On"},
            {"option.bottom", "Bottom"},
            {"option.top", "Top"},
        };
        break;
    }

    spdlog::debug("Installed the built-in translations for {}", lang_code(lang));
}
