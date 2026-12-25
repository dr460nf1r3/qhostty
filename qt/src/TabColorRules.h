#pragma once

#include "TabColors.h"

#include <QList>
#include <QObject>
#include <QString>

#include <cstdint>

namespace qhostty {

// Where the terminal of a tab is now.
struct TabPlace {
  // The SSH host, or empty on this computer.
  QString host;
  QString directory;
  bool isRoot = false;
  // Of the SSH connection, else of this computer.
  QString user = {};
  // The program in the foreground, which can be the shell.
  QString program = {};
};

struct TabColorRule {
  enum class Kind : std::uint8_t {
    Host,
    // Also the folders in it.
    Folder,
    // Any program that runs as root. It has no pattern.
    Root,
  };

  Kind kind = Kind::Host;
  // With the wildcards * and ?.
  QString pattern;
  TabColorRole colorRole = TabColorRole::None;

  [[nodiscard]] bool matches(const TabPlace& place) const;
  bool operator==(const TabColorRule&) const = default;
};

// The rules that color tabs automatically. The first match wins.
class TabColorRules final : public QObject {
  Q_OBJECT

 public:
  explicit TabColorRules(QObject* parent = nullptr);

  void load();
  // False if the settings cannot be written.
  [[nodiscard]] bool save(const QList<TabColorRule>& rules);
  [[nodiscard]] const QList<TabColorRule>& rules() const { return m_rules; }
  [[nodiscard]] TabColorRole colorFor(const TabPlace& place) const;

 signals:
  void changed();

 private:
  QList<TabColorRule> m_rules;
};

}  // namespace qhostty
