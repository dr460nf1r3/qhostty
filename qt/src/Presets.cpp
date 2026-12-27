#include "Presets.h"

#include "ContainerRuntime.h"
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
const QString containerKey = QStringLiteral("Container");
const QString userKey = QStringLiteral("ContainerUser");
const QString containerIcon = QStringLiteral("package-x-generic");
const QString shortcutName = QStringLiteral("qhostty-preset-shortcut");

QString label(const char* text) {
  return QCoreApplication::translate("Presets", text);
}

QString withoutTilde(const QString& path) {
  return path == u'~' || path.startsWith(QStringLiteral("~/"))
             ? QDir::homePath() + path.mid(1)
             : path;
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
  for (const Container& container : list.containers()) {
    Preset preset = {container.displayName(), {}, {}};
    preset.container = container;
    presets.append(preset);
  }
  fillFixedMenu(menu, owner, presets, containerIcon,
                list.isKnown()
                    ? label(QT_TRANSLATE_NOOP("Presets", "No Containers"))
                    : label(QT_TRANSLATE_NOOP("Presets", "Searching…")));
}

void addContainerMenu(QMenu* menu, const QWidget* owner) {
  auto* list = new ContainerList(menu);
  QMenu* containers =
      addFilledMenu(menu,
                    {label(QT_TRANSLATE_NOOP("Presets", "New Container Tab")),
                     containerIcon, QStringLiteral("qhostty-container-menu")},
                    [list, owner](QMenu* opened) {
                      fillContainerMenu(opened, owner, *list);
                    });
  // The first container can start later.
  const auto updateVisibility = [containers] {
    containers->menuAction()->setVisible(ContainerList::isAvailable());
  };
  updateVisibility();
  QObject::connect(menu, &QMenu::aboutToShow, containers, updateVisibility);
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
                                 QKeySequence::PortableText),
        Container::fromId(settings.value(containerKey).toString()),
        settings.value(userKey).toString()};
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
        settings.setValue(containerKey, preset.container
                                            ? preset.container->id()
                                            : QString());
        settings.setValue(userKey, preset.user);
      });
}

std::optional<Preset> findPreset(const QString& name) {
  const QList<Preset> presets = loadPresets();
  const auto found = std::find_if(
      presets.cbegin(), presets.cend(),
      [&name](const Preset& preset) { return preset.name == name; });
  return found == presets.cend() ? std::nullopt : std::optional(*found);
}

TerminalStart presetStart(const Preset& preset) {
  const QString directory = withoutTilde(preset.directory);
  if (!preset.container) {
    return {.directory = directory, .command = preset.command};
  }
  if (preset.container->runtime->sharesHome()) {
    return {
        .directory = directory,
        .command = preset.container->enterCommand({.command = preset.command})};
  }
  return {.command =
              preset.container->enterCommand({.command = preset.command,
                                              .directory = preset.directory,
                                              .user = preset.user})};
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
                            .overriddenBy(presetStart(preset));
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
  app->openTab(presetStart(preset))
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
