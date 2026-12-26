#pragma once

#include <QJsonObject>
#include <QList>
#include <QPointer>
#include <QWidget>

#include <cstdint>
#include <functional>

class QBoxLayout;
class QSplitter;

// Arranges widgets (the leaves) in a host widget with nested splitters. A leaf
// can be any widget except a splitter.
class SplitTree final {
  Q_DISABLE_COPY_MOVE(SplitTree)

 public:
  enum class Direction : std::uint8_t {
    Left,
    Right,
    Up,
    Down,
  };

  // Where a leaf was before it left the tree.
  class Place {
    friend class SplitTree;

    // The leaf or the splitter next to it.
    QPointer<QWidget> m_neighbor;
    Qt::Orientation m_orientation = Qt::Horizontal;
    bool m_beforeNeighbor = false;
    // Of the splitter, with the leaf.
    QList<int> m_sizes;
  };

  using SaveLeaf = std::function<QJsonObject(QWidget* leaf)>;
  using LoadLeaf = std::function<QWidget*(const QJsonObject& state)>;

  // Adds a layout to the host.
  explicit SplitTree(QWidget* host);

  // From left to right and top to bottom.
  [[nodiscard]] QList<QWidget*> leaves() const;

  // Only for an empty tree.
  void insertFirst(QWidget* leaf);
  // Gives the leaf half of the space of the target. Ends the zoom.
  void insert(QWidget* leaf, QWidget* target, Direction direction);
  // Removes the leaf, which then has no parent, and ends the zoom. The hidden
  // leaves of a zoomed tree have no size, so end the zoom before if you need
  // the place.
  Place take(QWidget* leaf);
  // Ends the zoom. False if the neighbor is no longer in the tree.
  [[nodiscard]] bool putBack(QWidget* leaf, const Place& place);

  // The nearest leaf in the direction, or null.
  [[nodiscard]] QWidget* neighbor(const QWidget* leaf,
                                  Direction direction) const;
  // Moves an edge of the leaf. False if there is no other leaf or no space.
  bool resize(QWidget* leaf, Direction direction, int amount);
  void equalize();

  // The only leaf that is shown, or null.
  [[nodiscard]] QWidget* zoomed() const { return m_zoomed; }
  // Null shows all leaves.
  void setZoomed(QWidget* leaf);

  // The splitters, with the state of each leaf from the function.
  [[nodiscard]] QJsonObject save(const SaveLeaf& saveLeaf) const;
  // Only for an empty tree.
  void load(const QJsonObject& state, const LoadLeaf& loadLeaf);

 private:
  // A leaf or a splitter, or null for an empty tree.
  [[nodiscard]] QWidget* root() const;
  void replace(QWidget* current, QWidget* replacement);
  void collapse(QSplitter* splitter);
  void updateVisibility();

  QWidget* m_host;
  QBoxLayout* m_layout;
  QWidget* m_zoomed = nullptr;
};
