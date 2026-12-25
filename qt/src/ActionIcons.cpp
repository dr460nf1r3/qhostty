#include "ActionIcons.h"

#include <QString>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace qhostty {
namespace {

struct ActionIcon {
  QLatin1StringView action;
  QLatin1StringView icon;
};

// Names from the freedesktop.org icon naming specification and from Breeze.
// Konsole uses the same ones for the same actions.
constexpr std::array actionIcons{
    ActionIcon{"clear_screen"_L1, "edit-clear-history"_L1},
    ActionIcon{"close_all_windows"_L1, "window-close"_L1},
    ActionIcon{"close_surface"_L1, "view-close"_L1},
    ActionIcon{"close_tab"_L1, "tab-close"_L1},
    ActionIcon{"check_for_updates"_L1, "update-none"_L1},
    ActionIcon{"close_tab:other"_L1, "tab-close-other"_L1},
    ActionIcon{"close_window"_L1, "window-close"_L1},
    ActionIcon{"copy_title_to_clipboard"_L1, "edit-copy"_L1},
    ActionIcon{"copy_to_clipboard"_L1, "edit-copy"_L1},
    ActionIcon{"copy_url_to_clipboard"_L1, "edit-copy"_L1},
    ActionIcon{"decrease_font_size"_L1, "format-font-size-less"_L1},
    ActionIcon{"end_search"_L1, "dialog-close"_L1},
    ActionIcon{"equalize_splits"_L1, "distribute-horizontal-equal"_L1},
    ActionIcon{"goto_split:down"_L1, "go-down"_L1},
    ActionIcon{"goto_split:left"_L1, "go-previous"_L1},
    ActionIcon{"goto_split:next"_L1, "go-next"_L1},
    ActionIcon{"goto_split:previous"_L1, "go-previous"_L1},
    ActionIcon{"goto_split:right"_L1, "go-next"_L1},
    ActionIcon{"goto_split:up"_L1, "go-up"_L1},
    ActionIcon{"goto_window:next"_L1, "go-next"_L1},
    ActionIcon{"goto_window:previous"_L1, "go-previous"_L1},
    ActionIcon{"increase_font_size"_L1, "format-font-size-more"_L1},
    ActionIcon{"inspector"_L1, "tools-report-bug"_L1},
    ActionIcon{"jump_to_prompt:-1"_L1, "go-up"_L1},
    ActionIcon{"jump_to_prompt:1"_L1, "go-down"_L1},
    ActionIcon{"move_tab:-1"_L1, "go-previous"_L1},
    ActionIcon{"move_tab:1"_L1, "go-next"_L1},
    ActionIcon{"move_tab_to_new_window"_L1, "tab-detach"_L1},
    ActionIcon{"navigate_search:next"_L1, "go-down"_L1},
    ActionIcon{"navigate_search:previous"_L1, "go-up"_L1},
    ActionIcon{"new_split:auto"_L1, "view-split-effect"_L1},
    ActionIcon{"new_split:down"_L1, "view-split-top-bottom"_L1},
    ActionIcon{"new_split:left"_L1, "view-split-left-right"_L1},
    ActionIcon{"new_split:right"_L1, "view-split-left-right"_L1},
    ActionIcon{"new_split:up"_L1, "view-split-top-bottom"_L1},
    ActionIcon{"new_tab"_L1, "tab-new"_L1},
    ActionIcon{"new_window"_L1, "window-new"_L1},
    ActionIcon{"open_config"_L1, "document-edit"_L1},
    ActionIcon{"open_config:settings"_L1, "configure"_L1},
    ActionIcon{"paste_from_clipboard"_L1, "edit-paste"_L1},
    ActionIcon{"paste_from_selection"_L1, "edit-paste"_L1},
    ActionIcon{"prompt_surface_title"_L1, "edit-rename"_L1},
    ActionIcon{"prompt_tab_title"_L1, "edit-rename"_L1},
    ActionIcon{"prompt_window_title"_L1, "edit-rename"_L1},
    ActionIcon{"quit"_L1, "application-exit"_L1},
    ActionIcon{"redo"_L1, "edit-redo"_L1},
    ActionIcon{"reload_config"_L1, "view-refresh"_L1},
    ActionIcon{"reset"_L1, "edit-reset"_L1},
    ActionIcon{"reset_font_size"_L1, "zoom-original"_L1},
    ActionIcon{"scroll_page_down"_L1, "go-down"_L1},
    ActionIcon{"scroll_page_up"_L1, "go-up"_L1},
    ActionIcon{"scroll_to_bottom"_L1, "go-bottom"_L1},
    ActionIcon{"scroll_to_selection"_L1, "go-jump"_L1},
    ActionIcon{"scroll_to_top"_L1, "go-top"_L1},
    ActionIcon{"search_selection"_L1, "edit-find"_L1},
    ActionIcon{"select_all"_L1, "edit-select-all"_L1},
    ActionIcon{"show_on_screen_keyboard"_L1, "input-keyboard-virtual"_L1},
    ActionIcon{"start_search"_L1, "edit-find"_L1},
    ActionIcon{"toggle_command_palette"_L1, "system-run"_L1},
    ActionIcon{"toggle_fullscreen"_L1, "view-fullscreen"_L1},
    ActionIcon{"toggle_maximize"_L1, "window-maximize"_L1},
    ActionIcon{"toggle_split_zoom"_L1, "zoom-fit-best"_L1},
    ActionIcon{"toggle_tab_overview"_L1, "view-grid"_L1},
    ActionIcon{"toggle_window_float_on_top"_L1, "window-keep-above"_L1},
    ActionIcon{"undo"_L1, "edit-undo"_L1},
    ActionIcon{"write_screen_file"_L1, "document-export"_L1},
    ActionIcon{"write_selection_file"_L1, "document-export"_L1},
};

QLatin1StringView iconName(QStringView action) {
  const auto found = std::find_if(
      actionIcons.cbegin(), actionIcons.cend(),
      [action](const ActionIcon& entry) { return entry.action == action; });
  return found == actionIcons.cend() ? QLatin1StringView() : found->icon;
}

}  // namespace

QIcon iconForAction(QStringView action) {
  QLatin1StringView name = iconName(action);
  const qsizetype colon = action.indexOf(u':');
  if (name.isEmpty() && colon >= 0) {
    // The parameter does not change the icon.
    name = iconName(action.first(colon));
  }
  return name.isEmpty() ? QIcon() : QIcon::fromTheme(QString(name));
}

}  // namespace qhostty
