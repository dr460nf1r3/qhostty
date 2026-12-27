#pragma once

#include "ScreenTexts.h"
#include "SearchPopup.h"

// Opens, inserts or copies a text that is on the screen of a terminal.
class TextPicker final : public SearchPopup {
  Q_OBJECT

 public:
  TextPicker(TerminalWidget* source, QWidget* parent);

 protected:
  void addRows(const QString& text) override;
  [[nodiscard]] QString description(qsizetype index) const override;
  void execute(qsizetype index) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void insert(qsizetype index);

  QList<qhostty::ScreenText> m_texts;
};
