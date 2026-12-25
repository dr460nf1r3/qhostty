#pragma once

#include "TabColorRules.h"

#include <QSettings>
#include <QString>

namespace qhostty {

// What the tabs show as their title. An empty format is the title that the
// program in the terminal sets.
struct TabTitleFormat {
  QString local;
  // For an SSH connection.
  QString remote;

  [[nodiscard]] static TabTitleFormat load(QSettings& settings);
  // False if the settings cannot be written.
  [[nodiscard]] bool save(QSettings& settings) const;
  [[nodiscard]] bool isEmpty() const {
    return local.isEmpty() && remote.isEmpty();
  }
  // The title is the one from the program. Empty without a format.
  [[nodiscard]] QString format(const TabPlace& place,
                               const QString& title) const;

  bool operator==(const TabTitleFormat&) const = default;
};

}  // namespace qhostty
