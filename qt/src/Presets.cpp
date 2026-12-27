#include "Presets.h"

#include "Containers.h"
#include "FilledMenu.h"
#include "GhosttyApp.h"
#include "Layouts.h"
#include "MainWindow.h"
#include "Places.h"
#include "PresetDialog.h"
#include "SettingsArray.h"
#include "SshHosts.h"
#include "SshLink.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QMenu>
#include <QShortcut>

#include <algorithm>
#include <utility>

namespace qhostty {
namespace {

const QString arrayKey = QStringLiteral("Presets");
const QString nameKey = QStringLiteral("Name");
const QString commandKey = QStringLiteral("Command");
const QString directoryKey = QStringLiteral("Directory");
const QString colorKey = QStringLiteral("TabColor");
const QString shortcutKey = QStringLiteral("Shortcut");
const QString containerIcon = QStringLiteral("package-x-generic");
const QString shortcutName = QStringLiteral("qhostty-preset-shortcut");

QString label(const char* text) {
  return QCoreApplication::translate("Presets", text);
}

TerminalStart terminalStart(const Preset& preset) {
  return {.directory = startDirectory(preset), .command = preset.command};
}

// A terminal can move to another window.
MainWindow* windowOf(const QWidget* owner) {
  return qobject_cast<MainWindow*>(owner->window());
}

void addPresetAction(QMenu* menu,
                     MainWindow* window,
                     const Preset& preset,
                     const QString& icon) {
  QString text = preset.name;
  text.replace(u'&', QStringLiteral("&&"));
  // Only the text: a shortcut of the action would conflict with the one of the
  // window.
  if (!preset.shortcut.isEmpty()) {
    text += u'\t' + preset.shortcut.toString(QKeySequence::NativeText);
  }
  QAction* action = menu->addAction(preset.colorRole == TabColorRole::None
                                        ? QIcon::fromTheme(icon)
                                        : tabColorIcon(preset.colorRole),
                                    text);
  QObject::connect(action, &QAction::triggered, window,
                   [window, preset]() { openPreset(window, preset); });
}

// Presets that are not from the user. The menu says so if there are none.
void fillFixedMenu(QMenu* menu,
                   const QWidget* owner,
                   const QList<Preset>& presets,
                   const QString& icon,
                   const QString& emptyText) {
  menu->clear();
  MainWindow* window = windowOf(owner);
  if (window != nullptr) {
    for (const Preset& preset : presets) {
      addPresetAction(menu, window, preset, icon);
    }
  }
  if (menu->isEmpty()) {
    menu->addAction(emptyText)->setEnabled(false);
  }
}

void fillSshMenu(QMenu* menu, const QWidget* owner) {
  QList<Preset> presets;
  for (const QString& host : sshHosts()) {
    presets.append(sshPreset(host));
  }
  fillFixedMenu(menu, owner, presets, QStringLiteral("network-server"),
                label(QT_TRANSLATE_NOOP("Presets", "No SSH Hosts")));
}

void fillContainerMenu(QMenu* menu,
                       const QWidget* owner,
                       const ContainerList& list) {
  QList<Preset> presets;
  for (const auto& [container, command] : list.containers()) {
    presets.append(Preset{container.displayName(), command, {}});
  }
  fillFixedMenu(menu, owner, presets, containerIcon,
                list.isKnown()
                    ? label(QT_TRANSLATE_NOOP("Presets", "No Containers"))
                    : label(QT_TRANSLATE_NOOP("Presets", "Searching…")));
}

void addContainerMenu(QMenu* menu, const QWidget* owner) {
  if (!ContainerList::isAvailable()) {
    return;
  }
  auto* list = new ContainerList(menu);
  QMenu* containers =
      addFilledMenu(menu,
                    {label(QT_TRANSLATE_NOOP("Presets", "New Container Tab")),
                     containerIcon, QStringLiteral("qhostty-container-menu")},
                    [list, owner](QMenu* opened) {
                      fillContainerMenu(opened, owner, *list);
                    });
  QObject::connect(containers, &QMenu::aboutToShow, list,
                   &ContainerList::refresh);
  QObject::connect(list, &ContainerList::changed, containers,
                   [list, containers, owner] {
                     fillContainerMenu(containers, owner, *list);
                   });
}

void fillPresetMenu(QMenu* menu, const QWidget* owner) {
  menu->clear();
  MainWindow* window = windowOf(owner);
  if (window == nullptr) {
    return;
  }
  const QList<Preset> presets = loadPresets();
  for (const Preset& preset : presets) {
    addPresetAction(menu, window, preset,
                    QStringLiteral("utilities-terminal-symbolic"));
  }
  if (!presets.isEmpty()) {
    menu->addSeparator();
  }
  QObject::connect(
      menu->addAction(QIcon::fromTheme(QStringLiteral("configure")),
                      label(QT_TRANSLATE_NOOP("Presets", "Edit Presets…"))),
      &QAction::triggered, window, [window]() {
        auto* dialog = new PresetDialog(loadPresets(), window);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(dialog, &QDialog::accepted, dialog, [dialog, window] {
          if (!savePresets(dialog->presets())) {
            window->showToast(
                label(QT_TRANSLATE_NOOP("Presets", "Cannot save the presets")));
          }
          for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (auto* other = qobject_cast<MainWindow*>(widget)) {
              updatePresetShortcuts(other);
            }
          }
        });
        dialog->open();
      });
}

}  // namespace

QList<Preset> loadPresets() {
  return readSettingsArray(arrayKey, [](const QSettings& settings) {
    return Preset{
        settings.value(nameKey).toString(),
        settings.value(commandKey).toString(),
        settings.value(directoryKey).toString(),
        tabColorRoleFromId(settings.value(colorKey).toString()),
        QKeySequence::fromString(settings.value(shortcutKey).toString(),
                                 QKeySequence::PortableText)};
  });
}

bool savePresets(const QList<Preset>& presets) {
  return writeSettingsArray(
      arrayKey, presets, [](QSettings& settings, const Preset& preset) {
        settings.setValue(nameKey, preset.name);
        settings.setValue(commandKey, preset.command);
        settings.setValue(directoryKey, preset.directory);
        settings.setValue(colorKey, tabColorId(preset.colorRole));
        settings.setValue(shortcutKey,
                          preset.shortcut.toString(QKeySequence::PortableText));
      });
}

std::optional<Preset> findPreset(const QString& name) {
  const QList<Preset> presets = loadPresets();
  const auto found = std::find_if(
      presets.cbegin(), presets.cend(),
      [&name](const Preset& preset) { return preset.name == name; });
  return found == presets.cend() ? std::nullopt : std::optional(*found);
}

QString startDirectory(const Preset& preset) {
  const QString& path = preset.directory;
  return path == u'~' || path.startsWith(QStringLiteral("~/"))
             ? QDir::homePath() + path.mid(1)
             : path;
}

bool isPresetShortcut(const QKeySequence& shortcut) {
  if (shortcut.count() != 1) {
    return false;
  }
  const QKeyCombination keys = shortcut[0];
  const bool isFunctionKey =
      keys.key() >= Qt::Key_F1 && keys.key() <= Qt::Key_F35;
  return isFunctionKey ||
         (keys.keyboardModifiers() &
          (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0;
}

void updatePresetShortcuts(MainWindow* window) {
  qDeleteAll(window->findChildren<QShortcut*>(shortcutName,
                                              Qt::FindDirectChildrenOnly));
  for (const Preset& preset : loadPresets()) {
    if (!isPresetShortcut(preset.shortcut)) {
      continue;
    }
    auto* shortcut = new QShortcut(preset.shortcut, window);
    shortcut->setObjectName(shortcutName);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, window,
                     [window, preset] { openPreset(window, preset); });
  }
}

void openPreset(MainWindow* window, const Preset& preset) {
  TerminalStart start = TerminalStart::inheriting(window->activeTerminal(),
                                                  GHOSTTY_SURFACE_CONTEXT_TAB)
                            .overriddenBy(terminalStart(preset));
  window->addTab(std::move(start));
  window->currentTab()->setColorRole(preset.colorRole);
}

void openPreset(GhosttyApp* app, const Preset& preset) {
  if (MainWindow* window = app->windowForNewTab()) {
    openPreset(window, preset);
    window->show();
    window->raise();
    window->activateWindow();
    return;
  }
  app->openTab(terminalStart(preset))
      ->currentTab()
      ->setColorRole(preset.colorRole);
}

void addPresetMenu(QMenu* menu, const QWidget* owner) {
  addFilledMenu(menu,
                {label(QT_TRANSLATE_NOOP("Presets", "New Tab from Preset")),
                 QStringLiteral("utilities-terminal-symbolic"),
                 QStringLiteral("qhostty-preset-menu")},
                [owner](QMenu* presets) { fillPresetMenu(presets, owner); });
}

Preset sshPreset(const QString& host) {
  return {host, SshLink{{}, host}.command(), {}, TabColorRole::None};
}

void addNewTabMenus(QMenu* menu, const QWidget* owner) {
  addFilledMenu(
      menu,
      {label(QT_TRANSLATE_NOOP("Presets", "New Tab in Place")),
       QStringLiteral("folder"), QStringLiteral("qhostty-places-menu")},
      [owner](QMenu* places) {
        fillFixedMenu(places, owner, placePresets(), QStringLiteral("folder"),
                      label(QT_TRANSLATE_NOOP("Presets", "No Places")));
      });
  addFilledMenu(
      menu,
      {label(QT_TRANSLATE_NOOP("Presets", "New SSH Tab")),
       QStringLiteral("network-server"), QStringLiteral("qhostty-ssh-menu")},
      [owner](QMenu* hosts) { fillSshMenu(hosts, owner); });
  addContainerMenu(menu, owner);
  addLayoutMenu(menu, owner);
}

}  // namespace qhostty
