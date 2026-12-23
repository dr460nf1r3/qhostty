#pragma once

#include <QHash>
#include <QObject>
#include <QString>

#include <memory>

class QTimer;
class QWidget;
namespace KActivities {
class Consumer;
}

// Remembers in which Plasma activity the user last used each window. Wayland
// does not tell a window its activity. Builds without PlasmaActivities have
// only one activity.
class ActivityTracker final : public QObject {
  Q_OBJECT

 public:
  explicit ActivityTracker(QObject* parent = nullptr);
  ~ActivityTracker() override;

  void add(const QWidget* window);
  void remove(const QWidget* window);
  // Also true if the activity is not known.
  [[nodiscard]] bool isInCurrentActivity(const QWidget* window) const;

 private:
  [[nodiscard]] QString current() const;

  std::unique_ptr<KActivities::Consumer> m_consumer;
  QTimer* m_timer;
  QHash<const QWidget*, QString> m_activities;
};
