#include "Presets.h"

#include "GhosttyApp.h"
#include "MainWindow.h"
#include "Places.h"
#include "PresetDialog.h"
#include "SshHosts.h"
#include "SshLink.h"
#include "TerminalTab.h"
#include "TerminalWidget.h"

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QMenu>
#include <QSettings>
#include <QShortcut>

#include <algorithm>

namespace qhostty {
namespace {

const QString arrayKey = QStringLiteral("Presets");
const QString nameKey = QStringLiteral("Name");
const QString commandKey = QStringLiteral("Command");
const QString directoryKey = QStringLiteral("Directory");
const QString colorKey = QStringLiteral("TabColor");
const QString shortcutKey = QStringLiteral("Shortcut");
const QString shortcutName = QStringLiteral("qhostty-preset-shortcut");

QString label(const char* text) {
  return QCoreApplication::translate("Presets", text);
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

void fillPlacesMenu(QMenu* menu, const QWidget* owner) {
  fillFixedMenu(menu, owner, placePresets(), QStringLiteral("folder"),
                label(QT_TRANSLATE_NOOP("Presets", "No Places")));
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
  QList<Preset> presets;
  QSettings settings;
  const int count = settings.beginReadArray(arrayKey);
  for (int index = 0; index < count; ++index) {
    settings.setArrayIndex(index);
    presets.append(
        {settings.value(nameKey).toString(),
         settings.value(commandKey).toString(),
         settings.value(directoryKey).toString(),
         tabColorRoleFromId(settings.value(colorKey).toString()),
         QKeySequence::fromString(settings.value(shortcutKey).toString(),
                                  QKeySequence::PortableText)});
  }
  settings.endArray();
  return presets;
}

bool savePresets(const QList<Preset>& presets) {
  QSettings settings;
  // A shorter array leaves old entries behind.
  settings.remove(arrayKey);
  settings.beginWriteArray(arrayKey, int(presets.size()));
  for (int index = 0; index < presets.size(); ++index) {
    const Preset& preset = presets.at(index);
    settings.setArrayIndex(index);
    settings.setValue(nameKey, preset.name);
    settings.setValue(commandKey, preset.command);
    settings.setValue(directoryKey, preset.directory);
    settings.setValue(colorKey, tabColorId(preset.colorRole));
    settings.setValue(shortcutKey,
                      preset.shortcut.toString(QKeySequence::PortableText));
  }
  settings.endArray();
  settings.sync();
  return settings.status() == QSettings::NoError;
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
  const QByteArray command = preset.command.toUtf8();
  const QByteArray directory = startDirectory(preset).toUtf8();
  TerminalTab* tab = window->currentTab();
  TerminalWidget* source = tab != nullptr ? tab->activeTerminal() : nullptr;
  const ghostty_surface_config_s inherited =
      source != nullptr ? source->inheritedConfig(GHOSTTY_SURFACE_CONTEXT_TAB)
                        : ghostty_surface_config_new();

  ghostty_surface_config_s config = inherited;
  if (!command.isEmpty()) {
    config.command = command.constData();
  }
  if (!directory.isEmpty()) {
    config.working_directory = directory.constData();
  }
  window->addTab(&config);
  if (source != nullptr) {
    ghostty_surface_config_s owned = inherited;
    source->freeInheritedConfig(owned);
  }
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
  const QByteArray command = preset.command.toUtf8();
  const QByteArray directory = startDirectory(preset).toUtf8();
  ghostty_surface_config_s config = ghostty_surface_config_new();
  config.command = command.isEmpty() ? nullptr : command.constData();
  config.working_directory =
      directory.isEmpty() ? nullptr : directory.constData();
  app->openTab(config)->currentTab()->setColorRole(preset.colorRole);
}

void addPresetMenu(QMenu* menu, const QWidget* owner) {
  QMenu* presets =
      menu->addMenu(label(QT_TRANSLATE_NOOP("Presets", "New Tab from Preset")));
  presets->setIcon(
      QIcon::fromTheme(QStringLiteral("utilities-terminal-symbolic")));
  presets->setObjectName(QStringLiteral("qhostty-preset-menu"));
  // Without an entry, the global menu of Plasma does not open it.
  fillPresetMenu(presets, owner);
  QObject::connect(presets, &QMenu::aboutToShow, presets,
                   [presets, owner]() { fillPresetMenu(presets, owner); });
}

Preset sshPreset(const QString& host) {
  return {host, SshLink{{}, host}.command(), {}, TabColorRole::None};
}

void addPlacesMenu(QMenu* menu, const QWidget* owner) {
  QMenu* places =
      menu->addMenu(label(QT_TRANSLATE_NOOP("Presets", "New Tab in Place")));
  places->setIcon(QIcon::fromTheme(QStringLiteral("folder")));
  places->setObjectName(QStringLiteral("qhostty-places-menu"));
  // Without an entry, the global menu of Plasma does not open it.
  fillPlacesMenu(places, owner);
  QObject::connect(places, &QMenu::aboutToShow, places,
                   [places, owner] { fillPlacesMenu(places, owner); });
}

void addSshMenu(QMenu* menu, const QWidget* owner) {
  QMenu* hosts =
      menu->addMenu(label(QT_TRANSLATE_NOOP("Presets", "New SSH Tab")));
  hosts->setIcon(QIcon::fromTheme(QStringLiteral("network-server")));
  hosts->setObjectName(QStringLiteral("qhostty-ssh-menu"));
  // Without an entry, the global menu of Plasma does not open it.
  fillSshMenu(hosts, owner);
  QObject::connect(hosts, &QMenu::aboutToShow, hosts,
                   [hosts, owner]() { fillSshMenu(hosts, owner); });
}

}  // namespace qhostty
