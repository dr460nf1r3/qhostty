#pragma once

#include <KParts/ReadOnlyPart>
#include <kde_terminal_interface.h>

#include <QAction>
#include <QList>

class EmbeddedTabs;
class QKeyEvent;

// The terminal for KDE applications such as Dolphin, Kate and Yakuake. It
// has the signals and slots of the part of Konsole that these use by name.
class QhosttyPart final : public KParts::ReadOnlyPart,
                          public TerminalInterface {
  Q_OBJECT
  Q_INTERFACES(TerminalInterface)

 public:
  QhosttyPart(QWidget* parentWidget,
              QObject* parent,
              const KPluginMetaData& metaData);

  void startProgram(const QString& program,
                    const QStringList& arguments) override;
  void showShellInDir(const QString& directory) override;
  void sendInput(const QString& text) override;
  int terminalProcessId() override;
  int foregroundProcessId() override;
  QString foregroundProcessName() override;
  QString currentWorkingDirectory() const override;

  // Qhostty has no profiles.
  QStringList availableProfiles() const override { return {}; }
  QString currentProfileName() const override { return {}; }
  bool setCurrentProfile(const QString&) override { return false; }
  QVariant profileProperty(const QString& name) const override;

  bool openUrl(const QUrl& url) override;

 public slots:
  void newTab();
  void createSession(const QString& profile, const QString& directory);
  void setContextMenuAdditionalActions(const QList<QAction*>& actions);
  void setMonitorActivityEnabled(bool enabled);
  void setMonitorSilenceEnabled(bool enabled);
  // Yakuake blurs its window if this is true.
  [[nodiscard]] bool isBlurEnabled() const;

 signals:
  void currentDirectoryChanged(const QString& directory);
  void overrideShortcut(QKeyEvent* event, bool& override);
  void activityDetected();
  void silenceDetected();

 protected:
  bool openFile() override { return false; }

 private:
  EmbeddedTabs* m_tabs;
};
