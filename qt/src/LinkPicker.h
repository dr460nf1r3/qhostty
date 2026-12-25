#pragma once

#include "SearchPopup.h"

#include <QStringList>

// Opens or copies a link that is on the screen of a terminal.
class LinkPicker final : public SearchPopup {
  Q_OBJECT

 public:
  LinkPicker(TerminalWidget* source, QWidget* parent);

 protected:
  void addRows(const QString& text) override;
  [[nodiscard]] QString description(qsizetype index) const override;
  void execute(qsizetype index) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  QStringList m_links;
};
