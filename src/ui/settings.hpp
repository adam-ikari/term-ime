#pragma once

#include "jsx.hpp"
#include "../core/config.hpp"
#include <functional>
#include <vector>

namespace ui {

// ============================================================================
// Settings Panel Types
// ============================================================================

// Settings menu item
struct SettingsItem {
    std::string label;
    std::string key;
    std::string description;                   // One-line explanation, shown under the focused row
    std::string value;                         // Internal value
    std::string display_value;                 // Display value (friendly name)
    std::vector<std::string> options;          // Available options for selection (internal)
    std::vector<std::string> display_options;  // Display names for options
    int selected_index = 0;
    // Non-empty means a header row with this text is drawn before this item.
    // Headers are not selectable: focus_index still indexes items.
    std::string group_header;
};

// Settings panel state
struct SettingsState {
    bool visible = false;
    int focus_index = 0;
    std::vector<SettingsItem> items;

    // Callbacks
    std::function<void(const std::string& key, const std::string& value)> on_change;
    std::function<void()> on_close;
};

// ============================================================================
// Settings Panel Component
// ============================================================================

// terminal_rows <= 0 or >= kPanelDesignRows keeps the fixed 19-row layout;
// a shorter terminal gets a scrollable viewport that follows the focus.
inline constexpr int kPanelDesignRows = 19;
Element SettingsPanel(SettingsState& state, int terminal_rows = 0);

// ============================================================================
// Settings Menu Actions
// ============================================================================

// Handle key press in settings panel
bool settings_handle_key(SettingsState& state, int key);

// Initialize settings from config
void settings_init(SettingsState& state, const AppConfig& config);

// Apply settings to config
void settings_apply(SettingsState& state, AppConfig& config);

}  // namespace ui