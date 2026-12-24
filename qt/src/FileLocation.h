#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace qhostty {

// A local file or folder, and the place in it that a text such as
// "main.cpp:42:7" names. The path is empty if there is no such file.
struct FileLocation {
  QString path;
  // Both start at 1. 0 means that the text has none.
  int line = 0;
  int column = 0;

  bool operator==(const FileLocation&) const = default;
};

// The existing file that all of the text names. Relative paths start at the
// working directory.
[[nodiscard]] FileLocation localFile(const QString& text,
                                     const QString& workingDirectory);

// The existing file that the text names at the offset.
[[nodiscard]] FileLocation localFileAt(const QString& text,
                                       qsizetype offset,
                                       const QString& workingDirectory);

// The existing file of a link at the offset. The link is a URL, or a path that
// can end too early, at a space or a bracket in the name of the file.
[[nodiscard]] FileLocation linkedFile(const QString& link,
                                      const QString& text,
                                      qsizetype offset,
                                      const QString& workingDirectory);

// The arguments that open the file at its line, for editors that can do so.
[[nodiscard]] std::optional<QStringList> editorArguments(
    const QString& desktopId,
    const FileLocation& location);

// Opens the default application for the file, at the line if possible.
bool openFile(const FileLocation& location);

}  // namespace qhostty
