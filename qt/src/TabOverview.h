#pragma once

#include <QList>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QWidget>

class QLineEdit;
class QListWidget;

// Shows a preview of each tab in a grid on top of the window, with a search
// field for the titles.
class TabOverview final : public QWidget {
  Q_OBJECT

 public:
  struct Tab {
    QString title;
    QPixmap preview;
  };

  static constexpr QSize previewSize{240, 150};

  TabOverview(const QList<Tab>& tabs, int current, QWidget* parent);

 signals:
  void tabSelected(int index);
  void closed();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

 private:
  void filter(const QString& text);
  void select();

  QLineEdit* m_search;
  QListWidget* m_list;
};
