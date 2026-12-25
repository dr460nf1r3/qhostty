#include "AboutDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QSysInfo>
#include <QVBoxLayout>

#include <ghostty.h>

namespace {
constexpr int iconSize = 96;

QString ghosttyVersion() {
  const ghostty_info_s info = ghostty_info();
  return QString::fromUtf8(info.version,
                           static_cast<qsizetype>(info.version_len));
}
}  // namespace

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
  setObjectName(QStringLiteral("qhostty-about"));
  setWindowTitle(tr("About Qhostty"));

  const auto createLabel = [this](const QString& text) {
    auto* label = new QLabel(text, this);
    label->setAlignment(Qt::AlignCenter);
    return label;
  };
  auto* icon = createLabel({});
  icon->setPixmap(QApplication::windowIcon().pixmap(iconSize));
  auto* name = createLabel(QStringLiteral("Qhostty"));
  QFont font = name->font();
  font.setBold(true);
  constexpr double titleScale = 1.6;
  font.setPointSizeF(font.pointSizeF() * titleScale);
  name->setFont(font);
  auto* versions = createLabel(versionText());
  versions->setTextInteractionFlags(Qt::TextSelectableByMouse);
  const auto link = [](const QString& url, const QString& text) {
    return QStringLiteral("<a href=\"%1\">%2</a>")
        .arg(url, text.toHtmlEscaped());
  };
  auto* links = createLabel(
      link(QStringLiteral("https://github.com/dr460nf1r3/qhostty"),
           tr("Source code")) +
      QStringLiteral(" · ") +
      link(QStringLiteral("https://github.com/dr460nf1r3/qhostty/releases"),
           tr("Releases")) +
      QStringLiteral(" · ") +
      link(QStringLiteral("https://ghostty.org/docs"),
           tr("Ghostty documentation")));
  links->setOpenExternalLinks(true);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
  auto* copy =
      buttons->addButton(tr("Copy Versions"), QDialogButtonBox::ActionRole);
  copy->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
  connect(copy, &QPushButton::clicked, this,
          [] { QApplication::clipboard()->setText(versionText()); });
  auto* updates =
      buttons->addButton(tr("Check for Updates"), QDialogButtonBox::ActionRole);
  updates->setIcon(QIcon::fromTheme(QStringLiteral("update-none")));
  connect(updates, &QPushButton::clicked, this,
          &AboutDialog::updateCheckRequested);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto* layout = new QVBoxLayout(this);
  layout->addWidget(icon);
  layout->addWidget(name);
  layout->addWidget(createLabel(tr("A Qt terminal with the Ghostty core")));
  layout->addWidget(versions);
  layout->addWidget(links);
  layout->addWidget(buttons);
  layout->setSizeConstraint(QLayout::SetFixedSize);
}

QString AboutDialog::version() {
  return QStringLiteral(QHOSTTY_VERSION);
}

QString AboutDialog::versionText() {
  QStringList lines;
  if (!version().isEmpty()) {
    lines.append(QStringLiteral("Qhostty: ") + version());
  }
  lines.append(QStringLiteral("Ghostty: ") + ghosttyVersion());
  lines.append(QStringLiteral("Qt: ") + QString::fromLatin1(qVersion()));
  lines.append(
      QStringLiteral("Platform: %1, %2")
          .arg(QGuiApplication::platformName(), QSysInfo::prettyProductName()));
  return lines.join(u'\n');
}
