#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <chrono>
#include <optional>
#include <variant>

class GhosttyApp;
class MainWindow;
class TerminalTab;
class TerminalWidget;

// Where a split was before it closed.
struct SplitPlace {
  QPointer<TerminalTab> tab;
  // The terminal or the splitter next to it.
  QPointer<QWidget> neighbor;
  Qt::Orientation orientation = Qt::Horizontal;
  bool beforeNeighbor = false;
  // Of the splitter, with the closed split.
  QList<int> sizes;
};

struct ClosedSplit {
  QPointer<TerminalWidget> terminal;
  SplitPlace place;
};

struct ClosedTab {
  QPointer<TerminalTab> tab;
  QString title;
  int index = 0;
  QPointer<MainWindow> window;
};

struct ClosedWindow {
  QList<ClosedTab> tabs;
  int currentIndex = 0;
  QByteArray geometry;
};

// Keeps closed terminals alive for undo-timeout, so that the undo action can
// bring them back with their processes.
class ClosedItems final : public QObject {
  Q_OBJECT

 public:
  explicit ClosedItems(GhosttyApp* app);
  ~ClosedItems() override;

  // On success, the terminals belong to this object. False if undo is off or
  // if the processes have already ended.
  [[nodiscard]] bool keep(const ClosedSplit& split);
  [[nodiscard]] bool keep(const ClosedTab& tab);
  [[nodiscard]] bool keep(const ClosedWindow& window);

  // False if there is nothing to undo or redo.
  bool undo();
  bool redo();
  [[nodiscard]] bool canUndo() const { return !m_closed.isEmpty(); }
  [[nodiscard]] bool canRedo() const { return !m_reopened.isEmpty(); }

  // Ends the processes of everything that is closed.
  void clear();
  // The same, and closes the next items at once.
  void stop();

 private:
  struct Closed {
    quint64 id = 0;
    std::variant<ClosedSplit, ClosedTab, ClosedWindow> item;
  };
  struct Reopened {
    quint64 id = 0;
    std::variant<QPointer<TerminalWidget>,
                 QPointer<TerminalTab>,
                 QPointer<MainWindow>>
        item;
  };

  [[nodiscard]] std::optional<std::chrono::milliseconds> timeout() const;
  bool add(std::variant<ClosedSplit, ClosedTab, ClosedWindow> item);
  void addReopened(decltype(Reopened::item) item);
  // The process of a closed terminal ended.
  void forget(const QWidget* widget);
  void expire(quint64 id);
  void reopen(const ClosedSplit& split);
  void reopen(const ClosedTab& tab);
  void reopen(const ClosedWindow& window);

  GhosttyApp* m_app;
  // The last item is the first to undo.
  QList<Closed> m_closed;
  QList<Reopened> m_reopened;
  quint64 m_lastId = 0;
  bool m_stopped = false;
  bool m_redoing = false;
};
