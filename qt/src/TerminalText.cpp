#include "TerminalText.h"

#include "FileLocation.h"

#include <QUrl>

namespace qhostty {

namespace {

constexpr ghostty_point_s topLeft{.tag = GHOSTTY_POINT_VIEWPORT,
                                  .coord = GHOSTTY_POINT_COORD_TOP_LEFT,
                                  .x = 0,
                                  .y = 0};
constexpr ghostty_point_s bottomRight{.tag = GHOSTTY_POINT_VIEWPORT,
                                      .coord = GHOSTTY_POINT_COORD_BOTTOM_RIGHT,
                                      .x = 0,
                                      .y = 0};

// Frees the text of the core.
QString takeText(ghostty_surface_t surface, ghostty_text_s& text) {
  QString result = QString::fromUtf8(text.text, qsizetype(text.text_len));
  ghostty_surface_free_text(surface, &text);
  return result;
}

QString readText(ghostty_surface_t surface,
                 const ghostty_point_s& from,
                 const ghostty_point_s& to) {
  if (surface == nullptr) {
    return {};
  }
  const ghostty_selection_s range{
      .top_left = from, .bottom_right = to, .rectangle = false};
  ghostty_text_s text = {};
  if (!ghostty_surface_read_text(surface, range, &text)) {
    return {};
  }
  return takeText(surface, text);
}

}  // namespace

QString viewportText(ghostty_surface_t surface) {
  return readText(surface, topLeft, bottomRight);
}

qsizetype viewportOffset(ghostty_surface_t surface,
                         uint32_t column,
                         uint32_t row) {
  const ghostty_point_s cell{.tag = GHOSTTY_POINT_VIEWPORT,
                             .coord = GHOSTTY_POINT_COORD_EXACT,
                             .x = column,
                             .y = row};
  if (readText(surface, cell, cell).trimmed().isEmpty()) {
    return -1;
  }
  return readText(surface, topLeft, cell).size() - 1;
}

QStringList viewportLinks(ghostty_surface_t surface, const QString& directory) {
  QStringList found;
  if (surface != nullptr) {
    ghostty_surface_enumerate_links(
        surface, &found,
        [](void* userdata, const char* text, uintptr_t length) {
          static_cast<QStringList*>(userdata)->prepend(
              QString::fromUtf8(text, static_cast<qsizetype>(length)));
        });
  }
  found.removeDuplicates();
  found.removeIf([&directory](const QString& link) {
    return QUrl(link).scheme().isEmpty() &&
           localFile(link, directory).path.isEmpty();
  });
  return found;
}

QList<TextLine> textLines(ghostty_surface_t surface, TextArea area) {
  QList<TextLine> lines;
  if (surface != nullptr) {
    ghostty_surface_enumerate_lines(
        surface, area == TextArea::Viewport, &lines,
        [](void* userdata, uint64_t row, const char* text, uintptr_t length) {
          static_cast<QList<TextLine>*>(userdata)->append(
              {row, QString::fromUtf8(text, static_cast<qsizetype>(length))});
        });
  }
  return lines;
}

QByteArray exportText(ghostty_surface_t surface,
                      ghostty_export_content_e content,
                      ghostty_export_format_e format) {
  ghostty_string_s text = {};
  if (surface == nullptr ||
      !ghostty_surface_export(surface, content, format, &text)) {
    return {};
  }
  const QByteArray result(text.ptr, static_cast<qsizetype>(text.len));
  ghostty_string_free(text);
  return result;
}

QString selectionText(ghostty_surface_t surface) {
  if (surface == nullptr || !ghostty_surface_has_selection(surface)) {
    return {};
  }
  ghostty_text_s text = {};
  if (!ghostty_surface_read_selection(surface, &text)) {
    return {};
  }
  return takeText(surface, text);
}

}  // namespace qhostty
