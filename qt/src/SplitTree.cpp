#include "SplitTree.h"

#include <QJsonArray>
#include <QLayoutItem>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <memory>

namespace {

using Direction = SplitTree::Direction;

const QString childrenKey = QStringLiteral("children");
const QString verticalKey = QStringLiteral("vertical");
const QString sizesKey = QStringLiteral("sizes");

// The gap in the direction counts before the sideways offset.
constexpr qint64 primaryWeight = 100000;

bool isHorizontal(Direction direction) {
  return direction == Direction::Left || direction == Direction::Right;
}

Qt::Orientation orientationOf(Direction direction) {
  return isHorizontal(direction) ? Qt::Horizontal : Qt::Vertical;
}

QSplitter* newSplitter(Qt::Orientation orientation) {
  auto* splitter = new QSplitter(orientation);
  splitter->setChildrenCollapsible(false);
  splitter->setHandleWidth(1);
  return splitter;
}

void collectLeaves(QWidget* widget, QList<QWidget*>& leaves) {
  if (const auto* splitter = qobject_cast<QSplitter*>(widget)) {
    for (int index = 0; index < splitter->count(); ++index) {
      collectLeaves(splitter->widget(index), leaves);
    }
  } else if (widget != nullptr) {
    leaves.append(widget);
  }
}

// Shows the zoomed leaf, or all leaves. A splitter without a shown leaf must
// hide, because it keeps its space. True if the widget is shown.
bool showContent(QWidget* widget, const QWidget* zoomed) {
  if (widget == nullptr) {
    return false;
  }
  bool shown = zoomed == nullptr || widget == zoomed;
  if (const auto* splitter = qobject_cast<QSplitter*>(widget)) {
    shown = false;
    for (int index = 0; index < splitter->count(); ++index) {
      shown = showContent(splitter->widget(index), zoomed) || shown;
    }
  }
  widget->setVisible(shown);
  return shown;
}

QJsonObject saveContent(QWidget* widget, const SplitTree::SaveLeaf& saveLeaf) {
  const auto* splitter = qobject_cast<const QSplitter*>(widget);
  if (splitter == nullptr) {
    return saveLeaf(widget);
  }
  QJsonArray children;
  QJsonArray sizes;
  for (int index = 0; index < splitter->count(); ++index) {
    children.append(saveContent(splitter->widget(index), saveLeaf));
    sizes.append(splitter->sizes().at(index));
  }
  return {{verticalKey, splitter->orientation() == Qt::Vertical},
          {childrenKey, children},
          {sizesKey, sizes}};
}

QWidget* loadContent(const QJsonObject& state,
                     const SplitTree::LoadLeaf& loadLeaf) {
  const QJsonArray children = state.value(childrenKey).toArray();
  if (children.isEmpty()) {
    return loadLeaf(state);
  }
  if (children.size() == 1) {
    return loadContent(children.first().toObject(), loadLeaf);
  }

  QSplitter* splitter = newSplitter(
      state.value(verticalKey).toBool() ? Qt::Vertical : Qt::Horizontal);
  QList<int> sizes;
  const QJsonArray savedSizes = state.value(sizesKey).toArray();
  for (qsizetype index = 0; index < children.size(); ++index) {
    splitter->addWidget(loadContent(children.at(index).toObject(), loadLeaf));
    sizes.append(savedSizes.at(index).toInt());
  }
  // A zoomed split hides the others, which then have no size.
  if (sizes.contains(0)) {
    sizes.fill(1);
  }
  splitter->setSizes(sizes);
  return splitter;
}

// Moves the edge of the pane at the index.
bool resizeAdjacent(QList<int>& sizes,
                    int index,
                    Direction direction,
                    int amount) {
  const bool positive =
      direction == Direction::Right || direction == Direction::Down;
  if (index < 0 || index >= sizes.size() || amount <= 0) {
    return false;
  }

  int neighbor = -1;
  int activeDelta = 0;
  if (positive && index + 1 < sizes.size()) {
    neighbor = index + 1;
    activeDelta = amount;
  } else if (positive && index > 0) {
    neighbor = index - 1;
    activeDelta = -amount;
  } else if (!positive && index > 0) {
    neighbor = index - 1;
    activeDelta = amount;
  } else if (!positive && index + 1 < sizes.size()) {
    neighbor = index + 1;
    activeDelta = -amount;
  } else {
    return false;
  }

  const int donor = activeDelta > 0 ? neighbor : index;
  const int appliedAmount = (std::min)(amount, sizes.at(donor) - 1);
  if (appliedAmount <= 0) {
    return false;
  }
  const int applied = activeDelta > 0 ? appliedAmount : -appliedAmount;
  sizes[index] += applied;
  sizes[neighbor] -= applied;
  return true;
}

}  // namespace

SplitTree::SplitTree(QWidget* host)
    : m_host(host), m_layout(new QVBoxLayout(host)) {
  m_layout->setContentsMargins(0, 0, 0, 0);
  m_layout->setSpacing(0);
}

QWidget* SplitTree::root() const {
  const QLayoutItem* item = m_layout->itemAt(0);
  return item != nullptr ? item->widget() : nullptr;
}

QList<QWidget*> SplitTree::leaves() const {
  QList<QWidget*> result;
  collectLeaves(root(), result);
  return result;
}

void SplitTree::insertFirst(QWidget* leaf) {
  m_layout->addWidget(leaf);
  updateVisibility();
}

void SplitTree::insert(QWidget* leaf, QWidget* target, Direction direction) {
  const bool horizontal = isHorizontal(direction);
  const bool before =
      direction == Direction::Left || direction == Direction::Up;
  const Qt::Orientation orientation = orientationOf(direction);
  // A new split changes the layout, which ends the zoom as in Ghostty. Hidden
  // splits have no size, so show them first.
  setZoomed(nullptr);
  const int available = horizontal ? target->width() : target->height();

  if (auto* parentSplitter = qobject_cast<QSplitter*>(target->parentWidget());
      parentSplitter != nullptr &&
      parentSplitter->orientation() == orientation) {
    const int targetIndex = parentSplitter->indexOf(target);
    const int leafIndex = before ? targetIndex : targetIndex + 1;
    QList<int> sizes = parentSplitter->sizes();
    parentSplitter->insertWidget(leafIndex, leaf);
    sizes.insert(leafIndex, available / 2);
    sizes[before ? targetIndex + 1 : targetIndex] = available - available / 2;
    parentSplitter->setSizes(sizes);
  } else {
    QSplitter* splitter = newSplitter(orientation);
    replace(target, splitter);
    if (before) {
      splitter->addWidget(leaf);
      splitter->addWidget(target);
    } else {
      splitter->addWidget(target);
      splitter->addWidget(leaf);
    }
    splitter->setSizes({available / 2, available - available / 2});
  }

  updateVisibility();
}

SplitTree::Place SplitTree::take(QWidget* leaf) {
  Place place;
  auto* splitter = qobject_cast<QSplitter*>(leaf->parentWidget());
  if (splitter != nullptr && splitter->count() > 1) {
    const int index = splitter->indexOf(leaf);
    place.m_beforeNeighbor = index == 0;
    place.m_neighbor = splitter->widget(place.m_beforeNeighbor ? 1 : index - 1);
    place.m_orientation = splitter->orientation();
    place.m_sizes = splitter->sizes();
  }

  leaf->setParent(nullptr);
  collapse(splitter);
  m_zoomed = nullptr;
  updateVisibility();
  return place;
}

bool SplitTree::putBack(QWidget* leaf, const Place& place) {
  QWidget* neighbor = place.m_neighbor;
  if (neighbor == nullptr || !m_host->isAncestorOf(neighbor)) {
    return false;
  }
  setZoomed(nullptr);
  auto* splitter = qobject_cast<QSplitter*>(neighbor->parentWidget());
  if (splitter == nullptr || splitter->orientation() != place.m_orientation) {
    splitter = newSplitter(place.m_orientation);
    replace(neighbor, splitter);
    splitter->addWidget(neighbor);
    neighbor->show();
  }
  const int neighborIndex = splitter->indexOf(neighbor);
  splitter->insertWidget(
      place.m_beforeNeighbor ? neighborIndex : neighborIndex + 1, leaf);
  if (splitter->count() == place.m_sizes.size()) {
    splitter->setSizes(place.m_sizes);
  }
  updateVisibility();
  return true;
}

QWidget* SplitTree::neighbor(const QWidget* leaf, Direction direction) const {
  const QList<QWidget*> all = leaves();
  if (!all.contains(leaf)) {
    return nullptr;
  }

  const auto rectOf = [this](const QWidget* widget) {
    return QRect(widget->mapTo(m_host, QPoint()), widget->size());
  };
  const QRect rect = rectOf(leaf);
  const bool horizontal = isHorizontal(direction);
  QWidget* best = nullptr;
  qint64 bestScore = (std::numeric_limits<qint64>::max)();
  for (QWidget* other : all) {
    const QRect otherRect = rectOf(other);
    // How far the other leaf is past the edge of this one.
    const int gap =
        direction == Direction::Left    ? rect.left() - otherRect.right()
        : direction == Direction::Right ? otherRect.left() - rect.right()
        : direction == Direction::Up    ? rect.top() - otherRect.bottom()
                                        : otherRect.top() - rect.bottom();
    // A leaf at the side shares no part of the edge.
    const bool faces = horizontal ? otherRect.top() <= rect.bottom() &&
                                        rect.top() <= otherRect.bottom()
                                  : otherRect.left() <= rect.right() &&
                                        rect.left() <= otherRect.right();
    if (gap <= 0 || !faces) {
      continue;
    }

    const QPoint offset = otherRect.center() - rect.center();
    const qint64 sideways = std::abs(horizontal ? offset.y() : offset.x());
    const qint64 score = gap * primaryWeight + sideways;
    if (score < bestScore) {
      bestScore = score;
      best = other;
    }
  }
  return best;
}

bool SplitTree::resize(QWidget* leaf, Direction direction, int amount) {
  const Qt::Orientation orientation = orientationOf(direction);
  QWidget* child = leaf;
  auto* splitter = qobject_cast<QSplitter*>(child->parentWidget());
  while (splitter != nullptr && splitter->orientation() != orientation) {
    child = splitter;
    splitter = qobject_cast<QSplitter*>(splitter->parentWidget());
  }
  if (splitter == nullptr) {
    return false;
  }

  QList<int> sizes = splitter->sizes();
  if (!resizeAdjacent(sizes, splitter->indexOf(child), direction, amount)) {
    return false;
  }
  splitter->setSizes(sizes);
  return true;
}

void SplitTree::equalize() {
  for (QSplitter* splitter : m_host->findChildren<QSplitter*>()) {
    splitter->setSizes(QList<int>(splitter->count(), 1));
  }
}

void SplitTree::setZoomed(QWidget* leaf) {
  if (m_zoomed == leaf) {
    return;
  }
  m_zoomed = leaf;
  updateVisibility();
  if (leaf == nullptr) {
    // Gives the shown splits their sizes now, not with the next event.
    for (QSplitter* splitter : m_host->findChildren<QSplitter*>()) {
      splitter->refresh();
    }
  }
}

QJsonObject SplitTree::save(const SaveLeaf& saveLeaf) const {
  QWidget* content = root();
  return content != nullptr ? saveContent(content, saveLeaf) : QJsonObject();
}

void SplitTree::load(const QJsonObject& state, const LoadLeaf& loadLeaf) {
  m_layout->addWidget(loadContent(state, loadLeaf));
  updateVisibility();
}

void SplitTree::replace(QWidget* current, QWidget* replacement) {
  if (auto* splitter = qobject_cast<QSplitter*>(current->parentWidget())) {
    splitter->replaceWidget(splitter->indexOf(current), replacement);
  } else {
    // The caller owns the old item.
    const std::unique_ptr<QLayoutItem> item(
        m_layout->replaceWidget(current, replacement));
  }
}

void SplitTree::collapse(QSplitter* splitter) {
  if (splitter == nullptr || splitter->count() != 1) {
    return;
  }

  QWidget* remaining = splitter->widget(0);
  remaining->setParent(nullptr);
  replace(splitter, remaining);
  splitter->deleteLater();
}

void SplitTree::updateVisibility() {
  showContent(root(), m_zoomed);
}
