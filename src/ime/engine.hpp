#pragma once

#include <string>
#include <vector>

enum class ImeState { Inactive, Composing, Selecting };

enum class ImeMode {
    Chinese,  // 中文模式 - 小写字母触发 IME
    English   // 英文模式 - 所有输入直接传递
};

struct Candidate {
    std::u32string text;
    std::string code;
};

// Where the candidate menu sits inside the engine's OWN paging. librime hands
// back one page at a time (menu/page_size in the schema), so "there is more"
// is not derivable from the candidate list alone: an empty tail means either
// "that was all" or "the rest is on the next page". Probing (page_down and
// looking at the list) would move the page under the user's feet, so the
// engine reports it instead — the bar needs it to draw its paging arrows.
struct ImeMenuPaging {
    bool prev_page = false;  // a page_up would land on a different page
    bool next_page = false;  // a page_down would land on a different page
};

class ImeEngine {
   public:
    virtual ~ImeEngine() = default;

    virtual bool input(char ch) = 0;
    virtual ImeState state() const = 0;
    virtual ImeMode mode() const = 0;
    // Changing the mode ends any in-progress composition (both directions):
    // a composition left alive under English mode would swallow the keys that
    // English mode promises to pass through. Setting the current mode again is
    // a no-op. toggle_mode() is set_mode() with the other mode.
    virtual void set_mode(ImeMode mode) = 0;
    virtual void toggle_mode() = 0;
    virtual std::string buffer() const = 0;
    virtual std::vector<Candidate> candidates() const = 0;
    // Paging state of the menu candidates() is describing. Both false when no
    // menu is up (or when the engine pages nothing).
    virtual ImeMenuPaging paging() const = 0;
    virtual std::u32string select(int index) = 0;
    // Select the candidate the bar shows at `index` when the menu is on a later
    // page than the selector's own position. librime maps a digit against the
    // selection's page, so after paging the digit can miss the shown candidate
    // (see RimeIme::select_page_head). Engines that keep the two aligned may
    // implement it as select(index); the default does exactly that.
    virtual std::u32string select_page_head(int index) { return select(index); }
    // Text librime committed as a side effect of the last key (punctuation's
    // full-width form, auto-commit, sentence commit). Drains the internal
    // commit queue: empty once nothing is pending. Keys that only start a
    // composition return empty here — use state() to tell the two apart.
    virtual std::u32string take_commit() = 0;
    virtual void backspace() = 0;  // delete one syllable char
    virtual void cancel() = 0;     // clear entire composition
    virtual void page_up() = 0;
    virtual void page_down() = 0;
};
