#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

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

// UTF-8 text, or empty if there is no such content.
[[nodiscard]] QByteArray exportText(ghostty_surface_t surface,
                                    ghostty_export_content_e content,
                                    ghostty_export_format_e format);

// The selected text, or an empty string.
[[nodiscard]] QString selectionText(ghostty_surface_t surface);

}  // namespace qhostty
