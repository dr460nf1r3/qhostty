#pragma once

#include "SearchPopup.h"

#include <QIcon>
#include <QList>
#include <QPointer>
#include <QString>

#include <ghostty_ext.h>

// Runs Ghostty commands by name.
class CommandPalette final : public SearchPopup {
  Q_OBJECT

 public:
  explicit CommandPalette(ghostty_config_t config,
                          TerminalWidget* source,
                          const QList<TerminalWidget*>& terminals,
                          QWidget* parent = nullptr);

  [[nodiscard]] int entryCount() const;

 protected:
  void addRows(const QString& text) override;
  [[nodiscard]] QString description(qsizetype index) const override;
  void execute(qsizetype index) override;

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

  QList<Entry> m_entries;
};
