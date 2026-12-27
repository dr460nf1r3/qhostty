#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>

#include <ghostty_ext.h>

namespace qhostty {

// The text that the terminal shows now, with one line per row.
[[nodiscard]] QString viewportText(ghostty_surface_t surface);

// The offset in the viewport text of a cell, or -1 if the cell is empty.
[[nodiscard]] qsizetype viewportOffset(ghostty_surface_t surface,
                                       uint32_t column,
                                       uint32_t row);

// The web addresses and the existing files on the screen, each one once. The
// last one comes first. Relative paths start at the directory.
[[nodiscard]] QStringList viewportLinks(ghostty_surface_t surface,
                                        const QString& directory);

struct TextLine {
  // Where it starts, from the top of the lines.
  quint64 row = 0;
  // A line that continues on the next row is not split.
  QString text;
};

enum class TextArea : std::uint8_t {
  Viewport,
  // Also the scrollback.
  Screen,
};

// The lines from top to bottom.
[[nodiscard]] QList<TextLine> textLines(ghostty_surface_t surface,
                                        TextArea area);

// UTF-8 text, or empty if there is no such content.
[[nodiscard]] QByteArray exportText(ghostty_surface_t surface,
                                    ghostty_export_content_e content,
                                    ghostty_export_format_e format);

// The selected text, or an empty string.
[[nodiscard]] QString selectionText(ghostty_surface_t surface);

}  // namespace qhostty
