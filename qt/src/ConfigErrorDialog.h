#pragma once

#include <QMessageBox>
#include <QStringList>

// The errors in the configuration, with a button to load it again.
class ConfigErrorDialog final : public QMessageBox {
  Q_OBJECT

 public:
  explicit ConfigErrorDialog(QWidget* parent = nullptr);

  void setMessages(const QStringList& messages);

 signals:
  void reloadRequested();
};
