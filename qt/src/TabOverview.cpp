#include "TabOverview.h"

#include "ListKeys.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QVBoxLayout>

namespace {

// All previews have the same size, so that the grid is even.
QIcon previewIcon(const QPixmap& preview, qreal scale) {
  QPixmap canvas(TabOverview::previewSize * scale);
  canvas.setDevicePixelRatio(scale);
  canvas.fill(Qt::transparent);
  if (!preview.isNull()) {
    QPixmap scaled =
        preview.scaled(TabOverview::previewSize * scale, Qt::KeepAspectRatio,
                       Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(scale);
    const QSizeF size = scaled.deviceIndependentSize();
    QPainter painter(&canvas);
    painter.drawPixmap(
        QPointF((TabOverview::previewSize.width() - size.width()) / 2,
                (TabOverview::previewSize.height() - size.height()) / 2),
        scaled);
  }
  // Without this, the view tints the selected preview.
  QIcon icon;
  icon.addPixmap(canvas, QIcon::Normal);
  icon.addPixmap(canvas, QIcon::Selected);
  return icon;
}

}  // namespace

TabOverview::TabOverview(const QList<Tab>& tabs, int current, QWidget* parent)
    : QWidget(parent),
      m_search(new QLineEdit(this)),
      m_list(new QListWidget(this)) {
  setObjectName(QStringLiteral("qhostty-tab-overview"));
  setAutoFillBackground(true);
  setAttribute(Qt::WA_DeleteOnClose, true);

  m_search->setPlaceholderText(tr("Search tabs"));
  m_search->setClearButtonEnabled(true);
  m_search->addAction(QIcon::fromTheme(QStringLiteral("edit-find")),
                      QLineEdit::LeadingPosition);
  m_search->installEventFilter(this);
  m_list->setViewMode(QListView::IconMode);
  m_list->setIconSize(previewSize);
  m_list->setGridSize(previewSize + QSize(24, 44));
  m_list->setResizeMode(QListView::Adjust);
  m_list->setMovement(QListView::Static);
  m_list->setUniformItemSizes(true);
  m_list->setTextElideMode(Qt::ElideMiddle);
  m_list->setFrameShape(QFrame::NoFrame);
  // Typing goes to the search field, also after a click on the list.
  m_list->setFocusPolicy(Qt::NoFocus);

  for (const Tab& tab : tabs) {
    auto* item = new QListWidgetItem(
        previewIcon(tab.preview, devicePixelRatioF()), tab.title, m_list);
    item->setToolTip(tab.title);
  }
  m_list->setCurrentRow(current);

  auto* layout = new QVBoxLayout(this);
  layout->addWidget(m_search);
  layout->addWidget(m_list, 1);

  connect(m_search, &QLineEdit::textChanged, this, &TabOverview::filter);
  connect(m_search, &QLineEdit::returnPressed, this, &TabOverview::select);
  connect(m_list, &QListWidget::itemClicked, this, &TabOverview::select);
  setFocusProxy(m_search);

  // Covers the parent.
  setGeometry(parent->rect());
  parent->installEventFilter(this);
}

bool TabOverview::eventFilter(QObject* watched, QEvent* event) {
  if (watched == m_search && event->type() == QEvent::KeyPress) {
    auto* keyEvent = static_cast<QKeyEvent*>(event);
    switch (keyEvent->key()) {
      case Qt::Key_Escape:
        close();
        return true;
      case Qt::Key_Left:
      case Qt::Key_Right:
        // The arrow keys edit the search text, if there is any.
        if (!m_search->text().isEmpty()) {
          break;
        }
        QCoreApplication::sendEvent(m_list, event);
        return true;
      default:
        if (qhostty::forwardListKey(keyEvent, m_list)) {
          return true;
        }
        break;
    }
  }
  if (watched == parent() && event->type() == QEvent::Resize) {
    setGeometry(parentWidget()->rect());
  }
  return QWidget::eventFilter(watched, event);
}

void TabOverview::closeEvent(QCloseEvent* event) {
  QWidget::closeEvent(event);
  emit closed();
}

void TabOverview::filter(const QString& text) {
  QListWidgetItem* first = nullptr;
  for (int row = 0; row < m_list->count(); ++row) {
    QListWidgetItem* item = m_list->item(row);
    item->setHidden(!item->text().contains(text, Qt::CaseInsensitive));
    if (first == nullptr && !item->isHidden()) {
      first = item;
    }
  }
  if (m_list->currentItem() == nullptr || m_list->currentItem()->isHidden()) {
    m_list->setCurrentItem(first);
  }
}

void TabOverview::select() {
  if (const QListWidgetItem* item = m_list->currentItem();
      item != nullptr && !item->isHidden()) {
    emit tabSelected(m_list->row(item));
    close();
  }
}
