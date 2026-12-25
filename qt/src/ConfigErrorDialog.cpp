#include "ConfigErrorDialog.h"

#include <QIcon>
#include <QPushButton>

ConfigErrorDialog::ConfigErrorDialog(QWidget* parent)
    : QMessageBox(QMessageBox::Warning,
                  tr("Configuration Errors"),
                  tr("One or more configuration errors were found. Fix the "
                     "errors and reload the configuration, or ignore them."),
                  QMessageBox::NoButton,
                  parent) {
  setAttribute(Qt::WA_DeleteOnClose, true);
  setWindowModality(Qt::NonModal);
  addButton(tr("Ignore"), QMessageBox::RejectRole);
  QPushButton* reload =
      addButton(tr("Reload Configuration"), QMessageBox::AcceptRole);
  reload->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
  connect(reload, &QPushButton::clicked, this,
          &ConfigErrorDialog::reloadRequested);
}

void ConfigErrorDialog::setMessages(const QStringList& messages) {
  setInformativeText(messages.join(u'\n'));
}
