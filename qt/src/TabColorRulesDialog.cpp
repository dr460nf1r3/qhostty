#include "TabColorRulesDialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace qhostty {
namespace {

enum Column {
  KindColumn,
  PatternColumn,
  ColorColumn,
  ColumnCount,
};

}  // namespace

TabColorRulesDialog::TabColorRulesDialog(const QList<TabColorRule>& rules,
                                         QWidget* parent)
    : QDialog(parent),
      m_table(new QTableWidget(0, ColumnCount, this)),
      m_remove(new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")),
                               tr("Remove"),
                               this)),
      m_up(new QPushButton(QIcon::fromTheme(QStringLiteral("go-up")),
                           tr("Up"),
                           this)),
      m_down(new QPushButton(QIcon::fromTheme(QStringLiteral("go-down")),
                             tr("Down"),
                             this)) {
  setWindowTitle(tr("Tab Color Rules"));
  resize(620, 360);
  m_table->setObjectName(QStringLiteral("qhostty-tab-color-rules"));
  m_table->setHorizontalHeaderLabels({tr("When"), tr("Is"), tr("Tab Color")});
  m_table->horizontalHeader()->setSectionResizeMode(PatternColumn,
                                                    QHeaderView::Stretch);
  m_table->verticalHeader()->hide();
  m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
  m_table->setSelectionMode(QAbstractItemView::SingleSelection);

  auto* help = new QLabel(
      tr("The first rule that matches colors the tab. * matches any text. A "
         "color from the tab menu comes first."),
      this);
  help->setWordWrap(true);
  auto* add = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")),
                              tr("Add"), this);
  add->setObjectName(QStringLiteral("qhostty-tab-color-rule-add"));
  auto* row = new QHBoxLayout();
  for (QPushButton* button : {add, m_remove, m_up, m_down}) {
    button->setAutoDefault(false);
    row->addWidget(button);
  }
  row->addStretch(1);
  auto* buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  auto* layout = new QVBoxLayout(this);
  layout->addWidget(help);
  layout->addWidget(m_table, 1);
  layout->addLayout(row);
  layout->addWidget(buttons);

  for (const TabColorRule& rule : rules) {
    insertRule(m_table->rowCount(), rule);
  }

  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(add, &QPushButton::clicked, this, [this] {
    insertRule(m_table->rowCount(),
               {TabColorRule::Kind::Host, {}, TabColorRole::Negative});
    m_table->selectRow(m_table->rowCount() - 1);
  });
  connect(m_remove, &QPushButton::clicked, this, [this] {
    m_table->removeRow(m_table->currentRow());
    updateButtons();
  });
  connect(m_up, &QPushButton::clicked, this, [this] { move(-1); });
  connect(m_down, &QPushButton::clicked, this, [this] { move(1); });
  // A click on a field in a row does not select the row.
  connect(
      qApp, &QApplication::focusChanged, m_table,
      [this](const QWidget*, const QWidget* now) {
        for (int index = 0; index < m_table->rowCount(); ++index) {
          for (int column = 0; column < ColumnCount; ++column) {
            if (now != nullptr && m_table->cellWidget(index, column) == now) {
              // In another column, the table takes the focus.
              m_table->setCurrentCell(index, column);
            }
          }
        }
      });
  connect(m_table, &QTableWidget::currentCellChanged, this,
          &TabColorRulesDialog::updateButtons);
  updateButtons();
}

QList<TabColorRule> TabColorRulesDialog::rules() const {
  QList<TabColorRule> result;
  for (int row = 0; row < m_table->rowCount(); ++row) {
    const TabColorRule rule = ruleAt(row);
    if (rule.kind == TabColorRule::Kind::Root || !rule.pattern.isEmpty()) {
      result.append(rule);
    }
  }
  return result;
}

void TabColorRulesDialog::insertRule(int row, const TabColorRule& rule) {
  m_table->insertRow(row);
  auto* kind = new QComboBox(m_table);
  kind->addItem(tr("SSH Host"), QVariant::fromValue(TabColorRule::Kind::Host));
  kind->addItem(tr("Folder"), QVariant::fromValue(TabColorRule::Kind::Folder));
  kind->addItem(tr("Root User"), QVariant::fromValue(TabColorRule::Kind::Root));
  auto* pattern = new QLineEdit(rule.pattern, m_table);
  auto* color = new QComboBox(m_table);
  for (const TabColorRole role : tabColorRoles()) {
    color->addItem(tabColorIcon(role), tabColorLabel(role),
                   QVariant::fromValue(role));
  }
  const auto kindChanged = [kind, pattern] {
    const auto value = kind->currentData().value<TabColorRule::Kind>();
    pattern->setEnabled(value != TabColorRule::Kind::Root);
    pattern->setPlaceholderText(value == TabColorRule::Kind::Folder
                                    ? QStringLiteral("~/work")
                                    : QStringLiteral("prod-*"));
  };
  connect(kind, &QComboBox::currentIndexChanged, pattern, kindChanged);
  kind->setCurrentIndex(kind->findData(QVariant::fromValue(rule.kind)));
  color->setCurrentIndex(color->findData(QVariant::fromValue(rule.colorRole)));
  kindChanged();
  m_table->setCellWidget(row, KindColumn, kind);
  m_table->setCellWidget(row, PatternColumn, pattern);
  m_table->setCellWidget(row, ColorColumn, color);
  // The table does not measure the fields.
  m_table->setColumnWidth(KindColumn, kind->sizeHint().width());
  m_table->setColumnWidth(ColorColumn, color->sizeHint().width());
}

TabColorRule TabColorRulesDialog::ruleAt(int row) const {
  const auto* kind =
      qobject_cast<QComboBox*>(m_table->cellWidget(row, KindColumn));
  const auto* pattern =
      qobject_cast<QLineEdit*>(m_table->cellWidget(row, PatternColumn));
  const auto* color =
      qobject_cast<QComboBox*>(m_table->cellWidget(row, ColorColumn));
  return {kind->currentData().value<TabColorRule::Kind>(),
          pattern->text().trimmed(),
          color->currentData().value<TabColorRole>()};
}

void TabColorRulesDialog::move(int offset) {
  const int from = m_table->currentRow();
  const int to = from + offset;
  if (from < 0 || to < 0 || to >= m_table->rowCount()) {
    return;
  }
  const TabColorRule rule = ruleAt(from);
  m_table->removeRow(from);
  insertRule(to, rule);
  m_table->selectRow(to);
}

void TabColorRulesDialog::updateButtons() {
  const int row = m_table->currentRow();
  m_remove->setEnabled(row >= 0);
  m_up->setEnabled(row > 0);
  m_down->setEnabled(row >= 0 && row + 1 < m_table->rowCount());
}

}  // namespace qhostty
