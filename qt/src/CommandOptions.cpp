#include "CommandOptions.h"

#include <algorithm>

namespace qhostty {

QString CommandOptions::value(QStringView name) const {
  for (auto option = options.crbegin(); option != options.crend(); ++option) {
    if (option->name == name) {
      return option->value;
    }
  }
  return {};
}

CommandOptions readOptions(const QStringList& arguments,
                           qsizetype start,
                           QLatin1StringView lettersWithValue,
                           const QList<QLatin1StringView>& namesWithValue) {
  CommandOptions result;
  qsizetype index = start;
  for (; index < arguments.size(); ++index) {
    const QString& argument = arguments.at(index);
    if (argument == QStringLiteral("--")) {
      ++index;
      break;
    }
    if (argument.size() < 2 || !argument.startsWith(u'-')) {
      break;
    }
    if (argument.startsWith(QStringLiteral("--"))) {
      const qsizetype equals = argument.indexOf(u'=');
      CommandOption option{argument.sliced(2), {}};
      if (equals >= 0) {
        option = {argument.sliced(2, equals - 2), argument.sliced(equals + 1)};
      } else if (namesWithValue.contains(option.name)) {
        option.value = arguments.value(++index);
      }
      result.options.append(option);
      continue;
    }
    // "-vp 22" and "-vp22" are both valid.
    for (qsizetype letter = 1; letter < argument.size(); ++letter) {
      CommandOption option{argument.at(letter), {}};
      const bool hasValue = lettersWithValue.contains(argument.at(letter));
      if (hasValue) {
        option.value = letter + 1 == argument.size()
                           ? arguments.value(++index)
                           : argument.sliced(letter + 1);
      }
      result.options.append(option);
      if (hasValue) {
        break;
      }
    }
  }
  result.operand = (std::min)(index, arguments.size());
  return result;
}

}  // namespace qhostty
