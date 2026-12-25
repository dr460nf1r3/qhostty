#pragma once

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QPointer>

#include <ghostty_ext.h>

class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class TerminalWidget;

class CommandPalette final : public QDialog {
  Q_OBJECT

 public:
  explicit CommandPalette(ghostty_config_t config,
                          TerminalWidget* source,
                          const QList<TerminalWidget*>& terminals,
                          QWidget* parent = nullptr);

  [[nodiscard]] int entryCount() const;

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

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
