#pragma once

#include <QDialog>

class AboutDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit AboutDialog(QWidget* parent = nullptr);

  // The versions as plain text, for a bug report. Not translated.
  [[nodiscard]] static QString versionText();
  // The version of Qhostty, or empty.
  [[nodiscard]] static QString version();

 signals:
  void updateCheckRequested();
};
