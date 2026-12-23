#include "ClipboardPreview.h"

#include <QCoreApplication>
#include <QList>

namespace qhostty {
namespace {

constexpr qsizetype maxCharacters = 500;
constexpr int maxLines = 15;

QString visible(char32_t codepoint) {
  if (codepoint == U'\n' || codepoint == U'\t') {
    return QString(QChar(codepoint));
  }
  // The Unicode control pictures, for example U+241B for escape.
  if (codepoint < 0x20) {
    return QString(QChar(0x2400 + codepoint));
  }
  if (codepoint == 0x7f) {
    return QString(QChar(0x2421));
  }
  switch (QChar::category(codepoint)) {
    case QChar::Other_Control:
    case QChar::Other_Format:
    case QChar::Other_Surrogate:
    case QChar::Other_PrivateUse:
    case QChar::Other_NotAssigned:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
      return QStringLiteral("<U+%1>")
          .arg(uint(codepoint), 4, 16, QLatin1Char('0'))
          .toUpper();
    default:
      return QString::fromUcs4(&codepoint, 1);
  }
}

}  // namespace

QString clipboardPreview(const QString& text) {
  const QList<uint> codepoints = text.toUcs4();
  QString result;
  qsizetype shown = 0;
  int lines = 1;
  for (; shown < codepoints.size() && shown < maxCharacters; ++shown) {
    if (codepoints[shown] == U'\n' && ++lines > maxLines) {
      break;
    }
    result += visible(codepoints[shown]);
  }
  if (const qsizetype hidden = codepoints.size() - shown; hidden > 0) {
    result += QStringLiteral("\n\n") +
              QCoreApplication::translate("ClipboardPreview",
                                          "Not shown: %1 more characters")
                  .arg(hidden);
  }
  return result;
}

}  // namespace qhostty
