#pragma once

#include <QList>
#include <QObject>

#include <cstdint>

class QStackedWidget;
class QWidget;

// Goes through the pages in last-used order until Ctrl is released, for
// Ctrl+Tab.
class RecentTabSwitcher final : public QObject {
  Q_OBJECT

 public:
  enum class Direction : std::uint8_t {
    Forward,
    Backward,
  };

  // The stack is also the parent.
  explicit RecentTabSwitcher(QStackedWidget* stack);

  // Call after the current page changed.
  void update();
  // The page to select, or null if there is no other one.
  [[nodiscard]] QWidget* next(Direction direction);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void finish();

  QStackedWidget* m_stack;
  // The last-used page is first. Only for comparison: a page can be gone.
  QList<const QWidget*> m_recent;
  bool m_switching = false;
};
