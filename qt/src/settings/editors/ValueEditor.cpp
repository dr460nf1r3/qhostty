#include "settings/editors/ValueEditor.h"

#include "settings/ConfigSchema.h"
#include "settings/editors/BasicEditors.h"
#include "settings/editors/FontFamilyEditor.h"
#include "settings/editors/FontStyleEditor.h"
#include "settings/editors/KeybindEditor.h"
#include "settings/editors/PaletteEditor.h"
#include "settings/editors/ShaderEditor.h"
#include "settings/editors/ThemeEditor.h"

#include <limits>

namespace qhostty {

namespace {

ValueEditor* createIntEditor(const ConfigOption& option, QWidget* parent) {
  using Limits = std::numeric_limits<int>;
  if (option.optional || !option.minimum || !option.maximum ||
      *option.minimum < (Limits::min)() || *option.maximum > (Limits::max)()) {
    return new TextEditor(OptionKind::Int, parent);
  }
  return new IntEditor(static_cast<int>(*option.minimum),
                       static_cast<int>(*option.maximum), parent);
}

}  // namespace

ValueEditor* createValueEditor(const ConfigOption& option, QWidget* parent) {
  if (option.key.startsWith(QStringLiteral("font-family"))) {
    return new FontFamilyEditor(parent);
  }
  if (option.key.startsWith(QStringLiteral("font-style"))) {
    return new FontStyleEditor(option.key == QStringLiteral("font-style")
                                   ? FontStyleEditor::Disabling::NotAllowed
                                   : FontStyleEditor::Disabling::Allowed,
                               parent);
  }
  if (option.key == QStringLiteral("custom-shader")) {
    return new ShaderEditor(parent);
  }
  if (option.kind == OptionKind::Keybind) {
    return new KeybindEditor(parent);
  }
  if (option.kind == OptionKind::Palette) {
    return new PaletteEditor(parent);
  }
  if (option.repeatable) {
    return new LinesEditor(parent);
  }

  const ChoiceEditor::Unset unset = option.optional
                                        ? ChoiceEditor::Unset::Allowed
                                        : ChoiceEditor::Unset::NotAllowed;
  switch (option.kind) {
    case OptionKind::Theme:
      return new ThemeEditor(parent);
    case OptionKind::Bool:
      if (option.optional) {
        return new ChoiceEditor(
            {QStringLiteral("true"), QStringLiteral("false")}, unset, parent);
      }
      return new BoolEditor(parent);
    case OptionKind::Enum:
      return new ChoiceEditor(option.values, unset, parent);
    case OptionKind::Flags:
      return new FlagsEditor(option.values, parent);
    case OptionKind::Int:
      return createIntEditor(option, parent);
    case OptionKind::Text:
    case OptionKind::Float:
    case OptionKind::String:
    case OptionKind::Color:
    case OptionKind::Duration:
    case OptionKind::Path:
    case OptionKind::Palette:
    case OptionKind::Keybind:
      break;
  }
  return new TextEditor(option.kind, parent);
}

}  // namespace qhostty
