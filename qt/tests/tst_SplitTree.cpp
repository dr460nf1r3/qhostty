#include "SplitTree.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSplitter>
#include <QtTest>

#include <algorithm>

using Direction = SplitTree::Direction;

class SplitTreeTest final : public QObject {
  Q_OBJECT

 private slots:
  void insertsInAllDirections_data();
  void insertsInAllDirections();
  void sharesSpaceOfTarget();
  void nestsOtherOrientation();
  void collapsesSplitters();
  void putsLeavesBack();
  void putsLeafBackAfterItsSplitter();
  void rejectsPlaceWithoutNeighbor();
  void findsNearestNeighbor();
  void ignoresLeavesAtTheSide();
  void rejectsMissingNeighbor();
  void resizesFromEitherEdge();
  void clampsAtMinimumSize();
  void resizesOuterSplitter();
  void equalizes();
  void zooms();
  void endsZoomForChanges();
  void savesAndLoads();
  void loadsSavedFormat();
};

namespace {

// A shown tree. The divider takes one pixel, so two leaves share 400.
class Window final : public QWidget {
 public:
  explicit Window(const QSize& size = {401, 401}) : tree(this) {
    resize(size);
    show();
  }

  QWidget* addFirst(const QString& name) {
    QWidget* leaf = newLeaf(name);
    tree.insertFirst(leaf);
    settle();
    return leaf;
  }

  QWidget* add(const QString& name, QWidget* target, Direction direction) {
    QWidget* leaf = newLeaf(name);
    tree.insert(leaf, target, direction);
    settle();
    return leaf;
  }

  static QWidget* newLeaf(const QString& name) {
    auto* leaf = new QWidget();
    leaf->setObjectName(name);
    return leaf;
  }

  // Removes old splitters and applies the layout.
  static void settle() {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
  }

  [[nodiscard]] QString names() const {
    QStringList result;
    for (const QWidget* leaf : tree.leaves()) {
      result.append(leaf->objectName());
    }
    return result.join(u' ');
  }

  [[nodiscard]] QList<QRect> geometries() const {
    QList<QRect> result;
    for (const QWidget* leaf : tree.leaves()) {
      result.append({leaf->mapTo(this, QPoint()), leaf->size()});
    }
    return result;
  }

  SplitTree tree;
};

QSplitter* splitterOf(const QWidget* leaf) {
  return qobject_cast<QSplitter*>(leaf->parentWidget());
}

QJsonObject saveName(const QWidget* leaf) {
  return {{QStringLiteral("name"), leaf->objectName()}};
}

QWidget* loadName(const QJsonObject& state) {
  return Window::newLeaf(state.value(QStringLiteral("name")).toString());
}

// The top leaf above the bottom leaf, and both on the left of the right one.
struct ThreeLeaves {
  Window window;
  QWidget* top = window.addFirst(QStringLiteral("top"));
  QWidget* right = window.add(QStringLiteral("right"), top, Direction::Right);
  QWidget* bottom = window.add(QStringLiteral("bottom"), top, Direction::Down);
};

}  // namespace

void SplitTreeTest::insertsInAllDirections_data() {
  QTest::addColumn<Direction>("direction");
  QTest::addColumn<QString>("names");
  QTest::addColumn<Qt::Orientation>("orientation");
  QTest::newRow("left") << Direction::Left << "b a" << Qt::Horizontal;
  QTest::newRow("right") << Direction::Right << "a b" << Qt::Horizontal;
  QTest::newRow("up") << Direction::Up << "b a" << Qt::Vertical;
  QTest::newRow("down") << Direction::Down << "a b" << Qt::Vertical;
}

void SplitTreeTest::insertsInAllDirections() {
  QFETCH(const Direction, direction);
  QFETCH(const QString, names);
  QFETCH(const Qt::Orientation, orientation);
  Window window;
  QVERIFY(window.tree.leaves().isEmpty());
  QWidget* first = window.addFirst(QStringLiteral("a"));
  QCOMPARE(first->size(), window.size());

  const QWidget* second = window.add(QStringLiteral("b"), first, direction);
  QCOMPARE(window.names(), names);
  QCOMPARE(splitterOf(first)->orientation(), orientation);
  QCOMPARE(splitterOf(second), splitterOf(first));
  QCOMPARE(splitterOf(first)->sizes(), QList<int>({200, 200}));
  QVERIFY(first->isVisible() && second->isVisible());
}

void SplitTreeTest::sharesSpaceOfTarget() {
  Window window;
  QWidget* first = window.addFirst(QStringLiteral("a"));
  QWidget* last = window.add(QStringLiteral("d"), first, Direction::Right);
  // The same splitter, and only the target gives space.
  window.add(QStringLiteral("c"), last, Direction::Left);
  QCOMPARE(window.names(), QStringLiteral("a c d"));
  QCOMPARE(splitterOf(first)->count(), 3);
  const QList<int> sizes = splitterOf(first)->sizes();
  QVERIFY(std::abs(sizes.at(0) - 200) <= 1);
  QVERIFY(std::abs(sizes.at(1) - 100) <= 1);
  QVERIFY(std::abs(sizes.at(2) - 100) <= 1);
}

void SplitTreeTest::nestsOtherOrientation() {
  const ThreeLeaves test;
  QCOMPARE(test.window.names(), QStringLiteral("top bottom right"));
  QSplitter* outer = splitterOf(test.right);
  QCOMPARE(outer->parentWidget(), &test.window);
  QCOMPARE(outer->orientation(), Qt::Horizontal);
  QCOMPARE(outer->widget(0), splitterOf(test.top));
  QCOMPARE(splitterOf(test.top)->orientation(), Qt::Vertical);
}

void SplitTreeTest::collapsesSplitters() {
  ThreeLeaves test;
  test.window.tree.take(test.bottom);
  QCOMPARE(test.bottom->parentWidget(), nullptr);
  delete test.bottom;
  Window::settle();
  QCOMPARE(test.window.names(), QStringLiteral("top right"));
  QCOMPARE(splitterOf(test.top), splitterOf(test.right));
  QCOMPARE(test.window.findChildren<QSplitter*>().size(), 1);

  test.window.tree.take(test.right);
  delete test.right;
  Window::settle();
  QCOMPARE(test.top->parentWidget(), &test.window);
  QCOMPARE(test.top->size(), test.window.size());
  QVERIFY(test.top->isVisible());
  QVERIFY(test.window.findChildren<QSplitter*>().isEmpty());

  test.window.tree.take(test.top);
  delete test.top;
  QVERIFY(test.window.tree.leaves().isEmpty());
}

void SplitTreeTest::putsLeavesBack() {
  ThreeLeaves test;
  splitterOf(test.right)->setSizes({150, 250});
  splitterOf(test.top)->setSizes({300, 100});
  Window::settle();
  const QList<QRect> before = test.window.geometries();
  for (QWidget* leaf : {test.top, test.bottom, test.right}) {
    const SplitTree::Place place = test.window.tree.take(leaf);
    Window::settle();
    QCOMPARE(test.window.tree.leaves().size(), 2);
    QVERIFY(test.window.tree.putBack(leaf, place));
    Window::settle();
    QCOMPARE(test.window.names(), QStringLiteral("top bottom right"));
    QCOMPARE(test.window.geometries(), before);
    QVERIFY(leaf->isVisible());
  }
}

void SplitTreeTest::putsLeafBackAfterItsSplitter() {
  // The last taken leaf comes back first.
  ThreeLeaves test;
  const SplitTree::Place bottom = test.window.tree.take(test.bottom);
  Window::settle();
  const SplitTree::Place top = test.window.tree.take(test.top);
  Window::settle();
  QCOMPARE(test.window.names(), QStringLiteral("right"));
  QVERIFY(test.window.tree.putBack(test.top, top));
  Window::settle();
  QVERIFY(test.window.tree.putBack(test.bottom, bottom));
  QCOMPARE(test.window.names(), QStringLiteral("top bottom right"));
}

void SplitTreeTest::rejectsPlaceWithoutNeighbor() {
  Window window;
  QWidget* first = window.addFirst(QStringLiteral("a"));
  QWidget* second = window.add(QStringLiteral("b"), first, Direction::Right);
  const SplitTree::Place place = window.tree.take(second);
  // The neighbor is in another tree, or it is gone.
  window.tree.take(first);
  Window other;
  other.tree.insertFirst(first);
  QVERIFY(!window.tree.putBack(second, place));
  QCOMPARE(second->parentWidget(), nullptr);
  delete first;
  QVERIFY(!window.tree.putBack(second, place));
  // The only leaf has no neighbor.
  window.tree.insertFirst(second);
  QVERIFY(!window.tree.putBack(second, window.tree.take(second)));
  delete second;
}

void SplitTreeTest::findsNearestNeighbor() {
  // Three leaves in a row, above a leaf with the full width.
  Window window({602, 401});
  QWidget* left = window.addFirst(QStringLiteral("left"));
  QWidget* lower = window.add(QStringLiteral("lower"), left, Direction::Down);
  QWidget* right = window.add(QStringLiteral("right"), left, Direction::Right);
  QWidget* middle =
      window.add(QStringLiteral("middle"), left, Direction::Right);
  splitterOf(left)->setSizes({200, 200, 200});
  Window::settle();
  const SplitTree& tree = window.tree;
  // The lower leaf is as near as the middle one, but not at the same height.
  QCOMPARE(tree.neighbor(left, Direction::Right), middle);
  QCOMPARE(tree.neighbor(right, Direction::Left), middle);
  QCOMPARE(tree.neighbor(middle, Direction::Down), lower);
  QCOMPARE(tree.neighbor(lower, Direction::Up), middle);
}

void SplitTreeTest::ignoresLeavesAtTheSide() {
  const ThreeLeaves test;
  const SplitTree& tree = test.window.tree;
  // The center of the right leaf is lower than that of the top leaf.
  QCOMPARE(tree.neighbor(test.top, Direction::Down), test.bottom);
  QCOMPARE(tree.neighbor(test.bottom, Direction::Up), test.top);
  QCOMPARE(tree.neighbor(test.right, Direction::Down), nullptr);
  QCOMPARE(tree.neighbor(test.right, Direction::Up), nullptr);
}

void SplitTreeTest::rejectsMissingNeighbor() {
  Window window;
  QWidget* first = window.addFirst(QStringLiteral("a"));
  window.add(QStringLiteral("b"), first, Direction::Right);
  QCOMPARE(window.tree.neighbor(first, Direction::Left), nullptr);
  QCOMPARE(window.tree.neighbor(first, Direction::Up), nullptr);
  const QWidget stranger;
  QCOMPARE(window.tree.neighbor(&stranger, Direction::Right), nullptr);
}

void SplitTreeTest::resizesFromEitherEdge() {
  Window window({101, 100});
  QWidget* first = window.addFirst(QStringLiteral("a"));
  QWidget* second = window.add(QStringLiteral("b"), first, Direction::Right);
  const QSplitter* splitter = splitterOf(first);
  QCOMPARE(splitter->sizes(), QList<int>({50, 50}));
  QVERIFY(window.tree.resize(first, Direction::Right, 10));
  QCOMPARE(splitter->sizes(), QList<int>({60, 40}));
  QVERIFY(window.tree.resize(first, Direction::Left, 5));
  QCOMPARE(splitter->sizes(), QList<int>({55, 45}));

  window.tree.equalize();
  QCOMPARE(splitter->sizes(), QList<int>({50, 50}));
  QVERIFY(window.tree.resize(second, Direction::Left, 10));
  QCOMPARE(splitter->sizes(), QList<int>({40, 60}));
  QVERIFY(window.tree.resize(second, Direction::Right, 5));
  QCOMPARE(splitter->sizes(), QList<int>({45, 55}));

  QVERIFY(!window.tree.resize(second, Direction::Right, 0));
  QVERIFY(!window.tree.resize(second, Direction::Down, 5));
  QCOMPARE(splitter->sizes(), QList<int>({45, 55}));
}

void SplitTreeTest::clampsAtMinimumSize() {
  Window window({13, 100});
  QWidget* first = window.addFirst(QStringLiteral("a"));
  window.add(QStringLiteral("b"), first, Direction::Right);
  QSplitter* splitter = splitterOf(first);
  splitter->setSizes({2, 10});
  QCOMPARE(splitter->sizes(), QList<int>({2, 10}));
  QVERIFY(window.tree.resize(first, Direction::Left, 50));
  QCOMPARE(splitter->sizes(), QList<int>({1, 11}));
  QVERIFY(!window.tree.resize(first, Direction::Left, 1));
}

void SplitTreeTest::resizesOuterSplitter() {
  ThreeLeaves test;
  QVERIFY(test.window.tree.resize(test.bottom, Direction::Right, 20));
  QCOMPARE(splitterOf(test.right)->sizes(), QList<int>({220, 180}));
  QCOMPARE(splitterOf(test.top)->sizes(), QList<int>({200, 200}));
}

void SplitTreeTest::equalizes() {
  ThreeLeaves test;
  splitterOf(test.right)->setSizes({100, 300});
  splitterOf(test.top)->setSizes({300, 100});
  test.window.tree.equalize();
  QCOMPARE(splitterOf(test.right)->sizes(), QList<int>({200, 200}));
  QCOMPARE(splitterOf(test.top)->sizes(), QList<int>({200, 200}));
}

void SplitTreeTest::zooms() {
  ThreeLeaves test;
  const QList<QRect> before = test.window.geometries();
  SplitTree& tree = test.window.tree;
  QCOMPARE(tree.zoomed(), nullptr);

  for (QWidget* leaf : {test.right, test.bottom}) {
    tree.setZoomed(leaf);
    Window::settle();
    QCOMPARE(tree.zoomed(), leaf);
    for (const QWidget* other : tree.leaves()) {
      QCOMPARE(other->isVisible(), other == leaf);
    }
  }

  QCOMPARE(test.bottom->size(), test.window.size());
  // The splitter of the hidden leaves must not keep its space.
  tree.setZoomed(test.right);
  Window::settle();
  QCOMPARE(test.right->size(), test.window.size());

  // The sizes are back without an event.
  tree.setZoomed(nullptr);
  QCOMPARE(tree.zoomed(), nullptr);
  QCOMPARE(test.window.geometries(), before);
  for (const QWidget* leaf : tree.leaves()) {
    QVERIFY(leaf->isVisible());
  }
}

void SplitTreeTest::endsZoomForChanges() {
  ThreeLeaves test;
  SplitTree& tree = test.window.tree;
  const auto allVisible = [&tree] {
    const QList<QWidget*> all = tree.leaves();
    return tree.zoomed() == nullptr &&
           std::all_of(all.cbegin(), all.cend(),
                       [](const QWidget* leaf) { return leaf->isVisible(); });
  };

  tree.setZoomed(test.top);
  QWidget* added =
      test.window.add(QStringLiteral("new"), test.top, Direction::Right);
  QVERIFY(allVisible());
  // Half of the size without the zoom.
  QVERIFY(std::abs(added->width() - 100) <= 1);

  tree.setZoomed(added);
  Window::settle();
  const SplitTree::Place place = tree.take(added);
  QVERIFY(allVisible());

  tree.setZoomed(test.right);
  QVERIFY(tree.putBack(added, place));
  QVERIFY(allVisible());
  QCOMPARE(test.window.names(), QStringLiteral("top new bottom right"));
}

void SplitTreeTest::savesAndLoads() {
  ThreeLeaves test;
  splitterOf(test.right)->setSizes({100, 300});
  splitterOf(test.top)->setSizes({150, 250});
  const QJsonObject state = test.window.tree.save(saveName);

  Window copy;
  copy.tree.load(
      QJsonDocument::fromJson(QJsonDocument(state).toJson()).object(),
      loadName);
  Window::settle();
  QCOMPARE(copy.names(), QStringLiteral("top bottom right"));
  QCOMPARE(copy.geometries(), test.window.geometries());
  QCOMPARE(copy.tree.save(saveName), state);

  // The hidden leaves of a zoomed tree have no size.
  test.window.tree.setZoomed(test.top);
  Window::settle();
  Window zoomed;
  zoomed.tree.load(test.window.tree.save(saveName), loadName);
  Window::settle();
  QCOMPARE(splitterOf(zoomed.tree.leaves().constLast())->sizes(),
           QList<int>({200, 200}));
  for (const QWidget* leaf : zoomed.tree.leaves()) {
    QVERIFY(leaf->isVisible());
  }
}

void SplitTreeTest::loadsSavedFormat() {
  // Sessions and layouts have this format. Do not change it.
  const QJsonObject state = QJsonDocument::fromJson(R"({
    "vertical": false,
    "sizes": [100, 300],
    "children": [
      {"name": "a"},
      {"vertical": true,
       "sizes": [250, 150],
       "children": [{"name": "b"}, {"name": "c"}]}
    ]
  })")
                                .object();
  Window window;
  window.tree.load(state, loadName);
  Window::settle();
  QCOMPARE(window.names(), QStringLiteral("a b c"));
  QCOMPARE(window.geometries(),
           QList<QRect>(
               {{0, 0, 100, 401}, {101, 0, 300, 250}, {101, 251, 300, 150}}));
  QCOMPARE(window.tree.save(saveName), state);

  // A single leaf has no splitter, and a splitter with one child is not used.
  const QJsonObject leaf{{QStringLiteral("name"), QStringLiteral("a")}};
  for (const QJsonObject& single :
       {leaf, QJsonObject{{QStringLiteral("children"), QJsonArray{leaf}}}}) {
    Window other;
    other.tree.load(single, loadName);
    QCOMPARE(other.names(), QStringLiteral("a"));
    QCOMPARE(other.tree.save(saveName), leaf);
  }
}

QTEST_MAIN(SplitTreeTest)
#include "tst_SplitTree.moc"
