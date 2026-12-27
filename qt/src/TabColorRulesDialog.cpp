#include "TabColorRulesDialog.h"

#include <QComboBox>
#include <QLineEdit>
#include <QTableWidget>

namespace qhostty {
namespace {

enum Column {
  KindColumn,
  PatternColumn,
  ColorColumn,
};

}  // namespace

TabColorRulesDialog::TabColorRulesDialog(const QList<TabColorRule>& rules,
                                         QWidget* parent)
    : RowsDialog(QStringLiteral("qhostty-tab-color-rules"), parent) {
  setTexts(tr("Tab Color Rules"),
           tr("The first rule that matches colors the tab. * matches "
              "any text. A color from the tab menu comes first."),
           {tr("When"), tr("Is"), tr("Tab Color")}, PatternColumn);
  QVariantList values;
  for (const TabColorRule& rule : rules) {
    values.append(QVariant::fromValue(rule));
  }
  setValues(values);
}

QList<TabColorRule> TabColorRulesDialog::rules() const {
  QList<TabColorRule> result;
  for (const QVariant& value : values()) {
    if (const auto rule = value.value<TabColorRule>();
        rule.kind == TabColorRule::Kind::Root || !rule.pattern.isEmpty()) {
      result.append(rule);
    }
  }
  return result;
}

void TabColorRulesDialog::fillRow(int row, const QVariant& value) {
  const auto rule = value.value<TabColorRule>();
  auto* kind = new QComboBox(table());
  kind->addItem(tr("SSH Host"), QVariant::fromValue(TabColorRule::Kind::Host));
  kind->addItem(tr("Folder"), QVariant::fromValue(TabColorRule::Kind::Folder));
  kind->addItem(tr("Container"),
                QVariant::fromValue(TabColorRule::Kind::Container));
  kind->addItem(tr("Root User"), QVariant::fromValue(TabColorRule::Kind::Root));
  auto* pattern = new QLineEdit(rule.pattern, table());
  auto* color = new QComboBox(table());
  for (const TabColorRole role : tabColorRoles()) {
    color->addItem(tabColorIcon(role), tabColorLabel(role),
                   QVariant::fromValue(role));
  }
  const auto kindChanged = [kind, pattern] {
    const auto chosen = kind->currentData().value<TabColorRule::Kind>();
    pattern->setEnabled(chosen != TabColorRule::Kind::Root);
    pattern->setPlaceholderText(chosen == TabColorRule::Kind::Folder
                                    ? QStringLiteral("~/work")
                                    : QStringLiteral("prod-*"));
  };
  connect(kind, &QComboBox::currentIndexChanged, pattern, kindChanged);
  kind->setCurrentIndex(kind->findData(QVariant::fromValue(rule.kind)));
  color->setCurrentIndex(color->findData(QVariant::fromValue(rule.colorRole)));
  kindChanged();
  table()->setCellWidget(row, KindColumn, kind);
  table()->setCellWidget(row, PatternColumn, pattern);
  table()->setCellWidget(row, ColorColumn, color);
  // The table does not measure the fields.
  table()->setColumnWidth(KindColumn, kind->sizeHint().width());
  table()->setColumnWidth(ColorColumn, color->sizeHint().width());
}

QVariant TabColorRulesDialog::valueAt(int row) const {
  const auto* kind =
      qobject_cast<QComboBox*>(table()->cellWidget(row, KindColumn));
  const auto* pattern =
      qobject_cast<QLineEdit*>(table()->cellWidget(row, PatternColumn));
  const auto* color =
      qobject_cast<QComboBox*>(table()->cellWidget(row, ColorColumn));
  return QVariant::fromValue(TabColorRule{
      kind->currentData().value<TabColorRule::Kind>(),
      pattern->text().trimmed(), color->currentData().value<TabColorRole>()});
}

QVariant TabColorRulesDialog::newValue() const {
  return QVariant::fromValue(
      TabColorRule{TabColorRule::Kind::Host, {}, TabColorRole::Negative});
}

}  // namespace qhostty
