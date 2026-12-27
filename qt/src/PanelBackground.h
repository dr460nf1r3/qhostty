#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

#include <ghostty.h>

class EmbeddedTabs;

// Makes the window of the host application transparent and blurred behind
// embedded terminals, for background-opacity and background-blur. Only the
// terminals show the desktop: the rest of the window stays opaque.
class PanelBackground final : public QObject {
  Q_OBJECT
  Q_DISABLE_COPY_MOVE(PanelBackground)

 public:
  explicit PanelBackground(EmbeddedTabs* tabs);
  ~PanelBackground() override;

  void applyConfig(ghostty_config_t config);
  void scheduleUpdate();
  [[nodiscard]] bool hasBlur() const { return m_blur; }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void update();
  void watchAncestors();
  void prepareHost();
  void updateBlur();
  static void updateBlur(QWidget* host);
  // The terminals with blur, in window coordinates.
  [[nodiscard]] QRegion blurRegion() const;

  EmbeddedTabs* m_tabs;
  QList<QPointer<QWidget>> m_watched;
  QPointer<QWidget> m_host;
  bool m_transparent = false;
  bool m_blur = false;
  bool m_hadBlur = false;
  bool m_updatePending = false;
  bool m_recreatingHost = false;
};
