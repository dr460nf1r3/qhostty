#include "RecentTabSwitcher.h"

#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QStackedWidget>

namespace {

QList<QWidget*> pagesOf(const QStackedWidget* stack) {
  QList<QWidget*> pages;
  for (int index = 0; index < stack->count(); ++index) {
    pages.append(stack->widget(index));
  }
  return pages;
}

}  // namespace

RecentTabSwitcher::RecentTabSwitcher(QStackedWidget* stack)
    : QObject(stack), m_stack(stack) {}

void RecentTabSwitcher::update() {
  const QList<QWidget*> pages = pagesOf(m_stack);
  m_recent.removeIf(
      [&pages](const QWidget* page) { return !pages.contains(page); });
  // The order stays while Ctrl+Tab goes through the pages.
  if (m_switching || m_stack->currentWidget() == nullptr) {
    return;
  }
  m_recent.removeAll(m_stack->currentWidget());
  m_recent.prepend(m_stack->currentWidget());
}

QWidget* RecentTabSwitcher::next(Direction direction) {
  update();
  // Pages that were never selected come last.
  const QList<QWidget*> pages = pagesOf(m_stack);
  for (const QWidget* page : pages) {
    if (!m_recent.contains(page)) {
      m_recent.append(page);
    }
  }
  const qsizetype count = m_recent.size();
  if (count < 2) {
    return nullptr;
  }
  if (!m_switching) {
    m_switching = true;
    // The release of Ctrl can go to any widget.
    qApp->installEventFilter(this);
  }
  const qsizetype current = m_recent.indexOf(m_stack->currentWidget());
  const qsizetype step = direction == Direction::Forward ? 1 : count - 1;
  return pages.at(pages.indexOf(m_recent.at((current + step) % count)));
}

bool RecentTabSwitcher::eventFilter(QObject* watched, QEvent* event) {
  const bool ctrlReleased =
      event->type() == QEvent::KeyRelease &&
      static_cast<QKeyEvent*>(event)->key() == Qt::Key_Control;
  if (ctrlReleased || event->type() == QEvent::MouseButtonPress ||
      (event->type() == QEvent::WindowDeactivate &&
       watched == m_stack->window())) {
    finish();
  }
  return QObject::eventFilter(watched, event);
}

void RecentTabSwitcher::finish() {
  if (m_switching) {
    m_switching = false;
    qApp->removeEventFilter(this);
    update();
  }
}
