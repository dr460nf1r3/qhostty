#include "SearchPopup.h"

#include "TerminalWidget.h"

#include <QApplication>
#include <QHeaderView>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QStyle>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Column : int {
  TextColumn,
  DetailColumn,
  ColumnCount,
};

// Some styles have a light selection with dark text. The icon for a selection
// is white and not visible there.
QIcon listIcon(const QIcon& icon, int size, qreal scale) {
  QPixmap pixmap = icon.pixmap(QSize(size, size), scale);
  if (pixmap.isNull()) {
    // Keeps the texts aligned.
    pixmap = QPixmap(size, size);
    pixmap.fill(Qt::transparent);
  }
  QIcon result;
  result.addPixmap(pixmap, QIcon::Normal);
  result.addPixmap(pixmap, QIcon::Selected);
  return result;
}

}  // namespace

SearchPopup::SearchPopup(TerminalWidget* source, QWidget* parent)
    : QFrame(parent),
      m_source(source),
      m_search(new QLineEdit(this)),
      m_list(new QTreeWidget(this)),
      m_description(new QLabel(this)) {
  setAttribute(Qt::WA_DeleteOnClose, true);
  setFrameShape(QFrame::StyledPanel);
  setAutoFillBackground(true);

  auto* layout = new QVBoxLayout(this);
  m_search->setClearButtonEnabled(true);
  m_search->addAction(QIcon::fromTheme(QStringLiteral("edit-find")),
                      QLineEdit::LeadingPosition);
  m_search->installEventFilter(this);
  m_list->setColumnCount(ColumnCount);
  m_list->setHeaderHidden(true);
  m_list->setRootIsDecorated(false);
  m_list->setUniformRowHeights(true);
  // Typing goes to the search field, also after a click on the list.
  m_list->setFocusPolicy(Qt::NoFocus);
  m_list->header()->setStretchLastSection(false);
  m_list->header()->setSectionResizeMode(TextColumn, QHeaderView::Stretch);
  m_list->header()->setSectionResizeMode(DetailColumn,
                                         QHeaderView::ResizeToContents);
  m_description->setWordWrap(true);
  layout->addWidget(m_search);
  layout->addWidget(m_list, 1);
  layout->addWidget(m_description);

  connect(m_search, &QLineEdit::textChanged, this, &SearchPopup::refresh);
  connect(m_list, &QTreeWidget::currentItemChanged, this,
          [this] { m_description->setText(description(currentIndex())); });
  connect(m_list, &QTreeWidget::itemClicked, this, &SearchPopup::executeItem);
  connect(m_search, &QLineEdit::returnPressed, this,
          [this] { executeItem(m_list->currentItem()); });
  connect(
      qApp, &QApplication::focusChanged, this,
      [this](const QWidget* /*old*/, const QWidget* now) {
        // Null while another window is active.
        if (now != nullptr && now->window() == window() && !isAncestorOf(now)) {
          close();
        }
      });

  if (parent != nullptr) {
    parent->installEventFilter(this);
    updatePosition();
  }
}

void SearchPopup::refresh() {
  m_list->clear();
  addRows(m_search->text());
  if (m_list->topLevelItemCount() > 0) {
    m_list->setCurrentItem(m_list->topLevelItem(0));
  } else {
    m_description->setText(description(-1));
  }
}

void SearchPopup::addRow(const Row& row, const QIcon& icon) {
  const int size =
      style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, this);
  auto* item = new QTreeWidgetItem(m_list, {row.text, row.detail});
  item->setIcon(TextColumn, listIcon(icon, size, devicePixelRatioF()));
  item->setTextAlignment(DetailColumn, Qt::AlignRight | Qt::AlignVCenter);
  item->setData(TextColumn, Qt::UserRole, row.index);
  item->setToolTip(TextColumn, row.toolTip);
}

qsizetype SearchPopup::currentIndex() const {
  const QTreeWidgetItem* item = m_list->currentItem();
  return item == nullptr ? -1
                         : item->data(TextColumn, Qt::UserRole).toLongLong();
}

void SearchPopup::executeItem(const QTreeWidgetItem* item) {
  if (item != nullptr) {
    execute(item->data(TextColumn, Qt::UserRole).toLongLong());
  }
}

bool SearchPopup::eventFilter(QObject* watched, QEvent* event) {
  if (watched == m_search && event->type() == QEvent::KeyPress) {
    switch (static_cast<QKeyEvent*>(event)->key()) {
      case Qt::Key_Up:
      case Qt::Key_Down:
      case Qt::Key_PageUp:
      case Qt::Key_PageDown:
        QCoreApplication::sendEvent(m_list, event);
        return true;
      case Qt::Key_Escape:
        close();
        return true;
      default:
        break;
    }
  }
  if (watched == parent() && event->type() == QEvent::Resize) {
    updatePosition();
  }
  return QFrame::eventFilter(watched, event);
}

void SearchPopup::showEvent(QShowEvent* event) {
  QFrame::showEvent(event);
  m_search->setFocus(Qt::ShortcutFocusReason);
}

void SearchPopup::closeEvent(QCloseEvent* event) {
  if (m_source != nullptr && isAncestorOf(QApplication::focusWidget())) {
    m_source->setFocus(Qt::OtherFocusReason);
  }
  QFrame::closeEvent(event);
}

void SearchPopup::updatePosition() {
  constexpr QSize largest(620, 420);
  constexpr int margin = 12;
  const QSize area = parentWidget()->size();
  const QSize size =
      largest.boundedTo(area - QSize(2 * margin, 2 * margin)).expandedTo({});
  setGeometry({{(area.width() - size.width()) / 2, margin}, size});
}
