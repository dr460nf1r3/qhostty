#pragma once

#include "SearchPopup.h"

#include <QList>
#include <QPointer>
#include <QString>

// Searches the text of several terminals, also in the scrollback. It searches
// the text from the time when it opens.
class TabSearch final : public SearchPopup {
  Q_OBJECT

 public:
  TabSearch(TerminalWidget* source,
            const QList<TerminalWidget*>& terminals,
            QWidget* parent);

 protected:
  void addRows(const QString& text) override;
  [[nodiscard]] QString description(qsizetype index) const override;
  void execute(qsizetype index) override;

 private:
  struct Line {
    QPointer<TerminalWidget> terminal;
    // From the top of the scrollback.
    quint64 row;
    QString text;
  };

  // The last lines of the source are first.
  QList<Line> m_lines;
};
