#include "BindingActions.h"

#include "MainWindow.h"
#include "ShortcutTranslation.h"
#include "TerminalWidget.h"

#include <QAction>
#include <QCoreApplication>
#include <QKeySequence>
#include <QMenu>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace qhostty {
namespace {

struct BindingAction {
  QLatin1StringView action;
  QLatin1StringView icon;
  // Only for actions in a menu. The command palette has the texts of Ghostty.
  const char* label = nullptr;
};

// Names from the freedesktop.org icon naming specification and from Breeze.
// Konsole uses the same ones for the same actions.
constexpr std::array bindingActions{
    BindingAction{"clear_screen"_L1, "edit-clear-history"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Clear")},
    BindingAction{"close_all_windows"_L1, "window-close"_L1},
    BindingAction{"close_surface"_L1, "view-close"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Close Split")},
    BindingAction{"close_tab"_L1, "tab-close"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Close Tab")},
    BindingAction{"check_for_updates"_L1, "update-none"_L1},
    BindingAction{"close_tab:other"_L1, "tab-close-other"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Close Other Tabs")},
    BindingAction{"close_window"_L1, "window-close"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Close Window")},
    BindingAction{"copy_title_to_clipboard"_L1, "edit-copy"_L1},
    BindingAction{"copy_to_clipboard"_L1, "edit-copy"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Copy")},
    BindingAction{"copy_url_to_clipboard"_L1, "edit-copy"_L1},
    BindingAction{
        "decrease_font_size"_L1, "format-font-size-less"_L1,
        QT_TRANSLATE_NOOP("TerminalContextMenu", "Decrease Font Size")},
    BindingAction{"end_search"_L1, "dialog-close"_L1},
    BindingAction{"equalize_splits"_L1, "distribute-horizontal-equal"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Equalize Splits")},
    BindingAction{"goto_split:down"_L1, "go-down"_L1},
    BindingAction{"goto_split:left"_L1, "go-previous"_L1},
    BindingAction{"goto_split:next"_L1, "go-next"_L1},
    BindingAction{"goto_split:previous"_L1, "go-previous"_L1},
    BindingAction{"goto_split:right"_L1, "go-next"_L1},
    BindingAction{"goto_split:up"_L1, "go-up"_L1},
    BindingAction{"goto_window:next"_L1, "go-next"_L1},
    BindingAction{"goto_window:previous"_L1, "go-previous"_L1},
    BindingAction{
        "increase_font_size"_L1, "format-font-size-more"_L1,
        QT_TRANSLATE_NOOP("TerminalContextMenu", "Increase Font Size")},
    BindingAction{"inspector"_L1, "tools-report-bug"_L1},
    BindingAction{"jump_to_prompt:-1"_L1, "go-up"_L1},
    BindingAction{"jump_to_prompt:1"_L1, "go-down"_L1},
    BindingAction{"move_tab:-1"_L1, "go-previous"_L1},
    BindingAction{"move_tab:1"_L1, "go-next"_L1},
    BindingAction{"move_tab_to_new_window"_L1, "tab-detach"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Detach Tab")},
    BindingAction{"navigate_search:next"_L1, "go-down"_L1},
    BindingAction{"navigate_search:previous"_L1, "go-up"_L1},
    BindingAction{
        "new_split:auto"_L1, "view-split-effect"_L1,
        QT_TRANSLATE_NOOP("TerminalContextMenu", "Split Automatically")},
    BindingAction{"new_split:down"_L1, "view-split-top-bottom"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Split Down")},
    BindingAction{"new_split:left"_L1, "view-split-left-right"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Split Left")},
    BindingAction{"new_split:right"_L1, "view-split-left-right"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Split Right")},
    BindingAction{"new_split:up"_L1, "view-split-top-bottom"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Split Up")},
    BindingAction{"new_tab"_L1, "tab-new"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "New Tab")},
    BindingAction{"new_window"_L1, "window-new"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "New Window")},
    BindingAction{
        "open_config"_L1, "document-edit"_L1,
        QT_TRANSLATE_NOOP("TerminalContextMenu", "Open Configuration")},
    BindingAction{"open_config:settings"_L1, "configure"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Settings…")},
    BindingAction{"paste_from_clipboard"_L1, "edit-paste"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Paste")},
    BindingAction{"paste_from_selection"_L1, "edit-paste"_L1},
    BindingAction{"prompt_surface_title"_L1, "edit-rename"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Change Title…")},
    BindingAction{"prompt_tab_title"_L1, "edit-rename"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Rename Tab…")},
    BindingAction{"prompt_window_title"_L1, "edit-rename"_L1},
    BindingAction{"quit"_L1, "application-exit"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Quit")},
    BindingAction{"redo"_L1, "edit-redo"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Redo Close")},
    BindingAction{
        "reload_config"_L1, "view-refresh"_L1,
        QT_TRANSLATE_NOOP("TerminalContextMenu", "Reload Configuration")},
    BindingAction{"reset"_L1, "edit-reset"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Reset")},
    BindingAction{"reset_font_size"_L1, "zoom-original"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Reset Font Size")},
    BindingAction{"scroll_page_down"_L1, "go-down"_L1},
    BindingAction{"scroll_page_up"_L1, "go-up"_L1},
    BindingAction{"scroll_to_bottom"_L1, "go-bottom"_L1},
    BindingAction{"scroll_to_selection"_L1, "go-jump"_L1},
    BindingAction{"scroll_to_top"_L1, "go-top"_L1},
    BindingAction{"search_selection"_L1, "edit-find"_L1},
    BindingAction{"select_all"_L1, "edit-select-all"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Select All")},
    BindingAction{"show_on_screen_keyboard"_L1, "input-keyboard-virtual"_L1},
    BindingAction{"start_search"_L1, "edit-find"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Find…")},
    BindingAction{"toggle_command_palette"_L1, "system-run"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Command Palette")},
    BindingAction{"toggle_fullscreen"_L1, "view-fullscreen"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Full Screen")},
    BindingAction{"toggle_maximize"_L1, "window-maximize"_L1},
    BindingAction{"toggle_split_zoom"_L1, "zoom-fit-best"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Zoom Split")},
    BindingAction{"toggle_tab_overview"_L1, "view-grid"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Tab Overview")},
    BindingAction{"toggle_window_float_on_top"_L1, "window-keep-above"_L1},
    BindingAction{"undo"_L1, "edit-undo"_L1,
                  QT_TRANSLATE_NOOP("TerminalContextMenu", "Undo Close")},
    BindingAction{"write_screen_file"_L1, "document-export"_L1},
    BindingAction{"write_selection_file"_L1, "document-export"_L1},
};

const BindingAction* findAction(QStringView action) {
  const auto find = [](QStringView name) {
    const auto found = std::find_if(
        bindingActions.cbegin(), bindingActions.cend(),
        [name](const BindingAction& entry) { return entry.action == name; });
    return found == bindingActions.cend() ? nullptr : &*found;
  };
  const BindingAction* found = find(action);
  const qsizetype colon = action.indexOf(u':');
  // An unknown parameter does not change the entry.
  return found == nullptr && colon >= 0 ? find(action.first(colon)) : found;
}

void updateShortcut(QAction* action, TerminalWidget* terminal) {
  // Only the text: a shortcut of the action would conflict with the keybind of
  // Ghostty.
  QString text = action->text().section(u'\t', 0, 0);
  const QKeySequence shortcut =
      shortcutForAction(terminal == nullptr ? nullptr : terminal->config(),
                        action->data().toString());
  if (!shortcut.isEmpty()) {
    text += u'\t' + shortcut.toString(QKeySequence::NativeText);
  }
  action->setText(text);
}

}  // namespace

QIcon iconForAction(QStringView action) {
  const BindingAction* found = findAction(action);
  return found == nullptr ? QIcon() : QIcon::fromTheme(QString(found->icon));
}

QString labelForAction(QStringView action) {
  const BindingAction* found = findAction(action);
  return found == nullptr || found->label == nullptr
             ? QString()
             : QCoreApplication::translate("TerminalContextMenu", found->label);
}

TerminalWidget* terminalOf(QWidget* owner) {
  if (auto* terminal = qobject_cast<TerminalWidget*>(owner)) {
    return terminal;
  }
  const auto* window = qobject_cast<MainWindow*>(owner);
  return window == nullptr ? nullptr : window->activeTerminal();
}

QAction* addBindingAction(QMenu* menu, QWidget* owner, const QString& action) {
  QAction* entry =
      menu->addAction(iconForAction(action), labelForAction(action));
  entry->setData(action);
  QObject::connect(entry, &QAction::triggered, owner, [owner, action] {
    if (TerminalWidget* terminal = terminalOf(owner)) {
      terminal->runBindingAction(action);
    }
  });
  QObject::connect(menu, &QMenu::aboutToShow, entry, [entry, owner] {
    updateShortcut(entry, terminalOf(owner));
  });
  return entry;
}

}  // namespace qhostty
