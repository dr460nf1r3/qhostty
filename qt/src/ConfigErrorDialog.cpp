#include "ConfigErrorDialog.h"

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
  connect(addButton(tr("Reload Configuration"), QMessageBox::AcceptRole),
          &QPushButton::clicked, this, &ConfigErrorDialog::reloadRequested);
}

void ConfigErrorDialog::setMessages(const QStringList& messages) {
  setInformativeText(messages.join(u'\n'));
}
