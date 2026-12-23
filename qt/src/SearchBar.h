#pragma once

#include <QFrame>

#include <optional>

class QLabel;
class QLineEdit;

// The search field of a terminal. Ghostty does the search itself.
class SearchBar final : public QFrame {
  Q_OBJECT

 public:
  explicit SearchBar(QWidget* parent = nullptr);

  // An empty text keeps the last one.
  void open(const QString& needle);
  void setTotal(std::optional<qsizetype> total);
  // The index starts at 0.
  void setSelected(std::optional<qsizetype> index);

 signals:
  void needleChanged(const QString& needle);
  void nextRequested();
  void previousRequested();
  void closeRequested();

 protected:
  void keyPressEvent(QKeyEvent* event) override;

 private:
  void updateCount();

  QLineEdit* m_edit;
  QLabel* m_count;
  std::optional<qsizetype> m_total = std::nullopt;
  std::optional<qsizetype> m_selected = std::nullopt;
};
