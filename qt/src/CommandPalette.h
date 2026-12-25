#pragma once

#include <QFrame>
#include <QIcon>
#include <QList>
#include <QPointer>

#include <ghostty_ext.h>

class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class TerminalWidget;

// Runs Ghostty commands by name. It is at the top of its parent, and closes
// when it loses the focus.
class CommandPalette final : public QFrame {
  Q_OBJECT

 public:
  explicit CommandPalette(ghostty_config_t config,
                          TerminalWidget* source,
                          const QList<TerminalWidget*>& terminals,
                          QWidget* parent = nullptr);

  [[nodiscard]] int entryCount() const;

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

 private:
  struct Entry {
    QString actionKey;
    QString action;
    QString title;
    QString description;
    QIcon icon;
    QString shortcut;
    QPointer<TerminalWidget> focusTarget;
  };

  void updatePosition();
  void load(ghostty_config_t config, const QList<TerminalWidget*>& terminals);
  void filter(const QString& text);
  void select(QTreeWidgetItem* item);
  void execute(QTreeWidgetItem* item);

  QPointer<TerminalWidget> m_source;
  QList<Entry> m_entries;
  QLineEdit* m_search;
  QTreeWidget* m_list;
  QLabel* m_description;
};
