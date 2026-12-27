#include "ScreenTexts.h"

#include "FileLocation.h"
#include "TerminalText.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <array>

namespace qhostty {
namespace {

struct Screen {
  QString text;
  // See viewportLinks.
  QStringList links;
  QString directory;
};

// One kind of text. To find another kind, add it to the table below.
struct TextKind {
  const char* label;
  const char* icon;
  bool opens;
  // The last one on the screen is first.
  QStringList (*find)(const Screen& screen);
};

QStringList matches(const QString& text, const QRegularExpression& pattern) {
  const int group = pattern.captureCount() > 0 ? 1 : 0;
  QStringList found;
  for (const QRegularExpressionMatch& match : pattern.globalMatch(text)) {
    found.prepend(match.captured(group));
  }
  return found;
}

bool isUrl(const QString& link) {
  return !QUrl(link).scheme().isEmpty();
}

QStringList findLinks(const Screen& screen) {
  QStringList found = screen.links;
  found.removeIf([](const QString& link) { return !isUrl(link); });
  return found;
}

QStringList findFiles(const Screen& screen) {
  QStringList found = screen.links;
  found.removeIf(isUrl);
  if (screen.directory.isEmpty()) {
    return found;
  }
  // Also the names that ls prints, which the links of Ghostty do not have.
  static const QRegularExpression word(
      QStringLiteral(R"re([^\s"'`()\[\]{}<>|;,*]*[^\s"'`()\[\]{}<>|;,*:])re"));
  static const QRegularExpression onlyDots(QStringLiteral(R"(\A[./]*\z)"));
  QStringList words = matches(screen.text, word);
  words.removeDuplicates();
  words.removeIf([&](const QString& name) {
    return onlyDots.match(name).hasMatch() ||
           localFile(name, screen.directory).path.isEmpty();
  });
  return found + words;
}

QStringList findHashes(const Screen& screen) {
  static const QRegularExpression hash(
      QStringLiteral(R"((?<![\w-])[0-9a-f]{7,64}(?![\w-]))"));
  QStringList found = matches(screen.text, hash);
  // A number, or a word such as "defaced".
  found.removeIf([](const QString& text) {
    const auto isDigit = [](QChar character) { return character.isDigit(); };
    return std::all_of(text.cbegin(), text.cend(), isDigit) ||
           std::none_of(text.cbegin(), text.cend(), isDigit);
  });
  return found;
}

QStringList findAddresses(const Screen& screen) {
  static const QRegularExpression address(
      QStringLiteral(
          R"((?<![\w:.])(?:\d{1,3}(?:\.\d{1,3}){3}(?!\w|\.\d)|(?=[a-f:]*\d)[0-9a-f:]*:[0-9a-f:]*:[0-9a-f:.]*[0-9a-f](?![\w:])))"),
      QRegularExpression::CaseInsensitiveOption);
  QStringList found = matches(screen.text, address);
  found.removeIf(
      [](const QString& text) { return QHostAddress(text).isNull(); });
  return found;
}

constexpr std::array textKinds{
    TextKind{QT_TRANSLATE_NOOP("ScreenTexts", "Link"), "internet-services",
             true, findLinks},
    TextKind{QT_TRANSLATE_NOOP("ScreenTexts", "File"), "document-open", true,
             findFiles},
    TextKind{QT_TRANSLATE_NOOP("ScreenTexts", "Hash"), "vcs-commit", false,
             findHashes},
    TextKind{QT_TRANSLATE_NOOP("ScreenTexts", "IP Address"), "network-server",
             false, findAddresses},
};

Screen readScreen(ghostty_surface_t surface, const QString& directory) {
  QStringList lines;
  for (const TextLine& line : textLines(surface, TextArea::Viewport)) {
    lines.append(line.text);
  }
  return {lines.join(u'\n'), viewportLinks(surface, directory), directory};
}

}  // namespace

QList<ScreenText> screenTexts(ghostty_surface_t surface,
                              const QString& directory,
                              const QList<TextPattern>& patterns) {
  const Screen screen = readScreen(surface, directory);
  QList<ScreenText> texts;
  QSet<QString> known;
  const auto add = [&texts, &known](const QStringList& found,
                                    const ScreenText& kind) {
    for (const QString& text : found) {
      if (!text.trimmed().isEmpty() && !known.contains(text)) {
        known.insert(text);
        texts.append({text, kind.kind, kind.icon, kind.opens});
      }
    }
  };
  for (const TextPattern& pattern : patterns) {
    const QRegularExpression expression(pattern.pattern,
                                        QRegularExpression::MultilineOption);
    if (expression.isValid()) {
      add(matches(screen.text, expression),
          {{}, pattern.name, QStringLiteral("edit-find"), false});
    }
  }
  for (const TextKind& kind : textKinds) {
    add(kind.find(screen),
        {{},
         QCoreApplication::translate("ScreenTexts", kind.label),
         QString::fromLatin1(kind.icon),
         kind.opens});
  }
  return texts;
}

}  // namespace qhostty
