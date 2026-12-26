#pragma once

#include <QCoreApplication>
#include <QKeyEvent>
#include <QWidget>

namespace qhostty {

// Sends the keys that move up and down from a search field to its list.
inline bool forwardListKey(QKeyEvent* event, QWidget* list) {
  switch (event->key()) {
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
      QCoreApplication::sendEvent(list, event);
      return true;
    default:
      return false;
  }
}

}  // namespace qhostty
