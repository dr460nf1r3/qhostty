#include "ShortcutTranslation.h"

#include <QChar>

#include <xkbcommon/xkbcommon.h>

#include <array>
#include <cstdint>

namespace qhostty {

namespace {

xkb_keysym_t keysymForKey(int key) {
  if (key >= Qt::Key_F1 && key <= Qt::Key_F35) {
    return XKB_KEY_F1 + static_cast<xkb_keysym_t>(key - Qt::Key_F1);
  }
  switch (key) {
    case Qt::Key_Backspace:
      return XKB_KEY_BackSpace;
    case Qt::Key_Return:
      return XKB_KEY_Return;
    case Qt::Key_Tab:
      return XKB_KEY_Tab;
    case Qt::Key_Delete:
      return XKB_KEY_Delete;
    case Qt::Key_End:
      return XKB_KEY_End;
    case Qt::Key_Home:
      return XKB_KEY_Home;
    case Qt::Key_Insert:
      return XKB_KEY_Insert;
    case Qt::Key_PageDown:
      return XKB_KEY_Page_Down;
    case Qt::Key_PageUp:
      return XKB_KEY_Page_Up;
    case Qt::Key_Down:
      return XKB_KEY_Down;
    case Qt::Key_Left:
      return XKB_KEY_Left;
    case Qt::Key_Right:
      return XKB_KEY_Right;
    case Qt::Key_Up:
      return XKB_KEY_Up;
    case Qt::Key_Escape:
      return XKB_KEY_Escape;
    case Qt::Key_Print:
      return XKB_KEY_Print;
    case Qt::Key_ScrollLock:
      return XKB_KEY_Scroll_Lock;
    case Qt::Key_Pause:
      return XKB_KEY_Pause;
    default:
      break;
  }
  if (key >= 0x20 && key < 0x01000000) {
    return xkb_utf32_to_keysym(QChar::toLower(static_cast<char32_t>(key)));
  }
  return XKB_KEY_NoSymbol;
}

Qt::Key physicalKey(ghostty_input_key_e key) {
  if (key >= GHOSTTY_KEY_DIGIT_0 && key <= GHOSTTY_KEY_DIGIT_9) {
    return static_cast<Qt::Key>(static_cast<int>(Qt::Key_0) +
                                static_cast<int>(key) -
                                static_cast<int>(GHOSTTY_KEY_DIGIT_0));
  }
  if (key >= GHOSTTY_KEY_A && key <= GHOSTTY_KEY_Z) {
    return static_cast<Qt::Key>(static_cast<int>(Qt::Key_A) +
                                static_cast<int>(key) -
                                static_cast<int>(GHOSTTY_KEY_A));
  }
  if (key >= GHOSTTY_KEY_F1 && key <= GHOSTTY_KEY_F25) {
    return static_cast<Qt::Key>(static_cast<int>(Qt::Key_F1) +
                                static_cast<int>(key) -
                                static_cast<int>(GHOSTTY_KEY_F1));
  }

  switch (key) {
    case GHOSTTY_KEY_BACKQUOTE:
      return Qt::Key_QuoteLeft;
    case GHOSTTY_KEY_BACKSLASH:
      return Qt::Key_Backslash;
    case GHOSTTY_KEY_BRACKET_LEFT:
      return Qt::Key_BracketLeft;
    case GHOSTTY_KEY_BRACKET_RIGHT:
      return Qt::Key_BracketRight;
    case GHOSTTY_KEY_COMMA:
      return Qt::Key_Comma;
    case GHOSTTY_KEY_EQUAL:
      return Qt::Key_Equal;
    case GHOSTTY_KEY_MINUS:
      return Qt::Key_Minus;
    case GHOSTTY_KEY_PERIOD:
      return Qt::Key_Period;
    case GHOSTTY_KEY_QUOTE:
      return Qt::Key_Apostrophe;
    case GHOSTTY_KEY_SEMICOLON:
      return Qt::Key_Semicolon;
    case GHOSTTY_KEY_SLASH:
      return Qt::Key_Slash;
    case GHOSTTY_KEY_BACKSPACE:
      return Qt::Key_Backspace;
    case GHOSTTY_KEY_ENTER:
      return Qt::Key_Return;
    case GHOSTTY_KEY_SPACE:
      return Qt::Key_Space;
    case GHOSTTY_KEY_TAB:
      return Qt::Key_Tab;
    case GHOSTTY_KEY_DELETE:
      return Qt::Key_Delete;
    case GHOSTTY_KEY_END:
      return Qt::Key_End;
    case GHOSTTY_KEY_HOME:
      return Qt::Key_Home;
    case GHOSTTY_KEY_INSERT:
      return Qt::Key_Insert;
    case GHOSTTY_KEY_PAGE_DOWN:
      return Qt::Key_PageDown;
    case GHOSTTY_KEY_PAGE_UP:
      return Qt::Key_PageUp;
    case GHOSTTY_KEY_ARROW_DOWN:
      return Qt::Key_Down;
    case GHOSTTY_KEY_ARROW_LEFT:
      return Qt::Key_Left;
    case GHOSTTY_KEY_ARROW_RIGHT:
      return Qt::Key_Right;
    case GHOSTTY_KEY_ARROW_UP:
      return Qt::Key_Up;
    case GHOSTTY_KEY_ESCAPE:
      return Qt::Key_Escape;
    case GHOSTTY_KEY_PRINT_SCREEN:
      return Qt::Key_Print;
    case GHOSTTY_KEY_SCROLL_LOCK:
      return Qt::Key_ScrollLock;
    case GHOSTTY_KEY_PAUSE:
      return Qt::Key_Pause;
    default:
      return Qt::Key_unknown;
  }
}
}  // namespace

QKeySequence shortcutForTrigger(ghostty_input_trigger_s trigger) {
  Qt::KeyboardModifiers modifiers;
  if (trigger.mods & GHOSTTY_MODS_SHIFT) {
    modifiers |= Qt::ShiftModifier;
  }
  if (trigger.mods & GHOSTTY_MODS_CTRL) {
    modifiers |= Qt::ControlModifier;
  }
  if (trigger.mods & GHOSTTY_MODS_ALT) {
    modifiers |= Qt::AltModifier;
  }
  if (trigger.mods & GHOSTTY_MODS_SUPER) {
    modifiers |= Qt::MetaModifier;
  }

  Qt::Key key = Qt::Key_unknown;
  if (trigger.tag == GHOSTTY_TRIGGER_PHYSICAL) {
    key = physicalKey(trigger.key.physical);
  } else if (trigger.tag == GHOSTTY_TRIGGER_UNICODE &&
             trigger.key.unicode >= 0x20 && trigger.key.unicode <= 0x00ffffff) {
    uint32_t codepoint = trigger.key.unicode;
    if (codepoint >= 'a' && codepoint <= 'z') {
      codepoint = codepoint - 'a' + 'A';
    }
    key = static_cast<Qt::Key>(codepoint);
  }
  return key == Qt::Key_unknown ? QKeySequence()
                                : QKeySequence(QKeyCombination(modifiers, key));
}

QKeySequence shortcutForAction(ghostty_config_t config, const QString& action) {
  if (config == nullptr) {
    return {};
  }
  const QByteArray binding = action.toUtf8();
  return shortcutForTrigger(ghostty_config_keybind_for_action(
      config, binding.constData(), static_cast<uintptr_t>(binding.size())));
}

QString portalTrigger(ghostty_input_trigger_s trigger) {
  const QKeySequence sequence = shortcutForTrigger(trigger);
  if (sequence.isEmpty()) {
    return {};
  }
  const xkb_keysym_t keysym = keysymForKey(sequence[0].key());
  std::array<char, 64> name = {};
  if (keysym == XKB_KEY_NoSymbol ||
      xkb_keysym_get_name(keysym, name.data(), name.size()) <= 0) {
    return {};
  }

  // Same order and names as GTK Ghostty.
  QString result;
  if (trigger.mods & GHOSTTY_MODS_SHIFT) {
    result += QStringLiteral("SHIFT+");
  }
  if (trigger.mods & GHOSTTY_MODS_CTRL) {
    result += QStringLiteral("CTRL+");
  }
  if (trigger.mods & GHOSTTY_MODS_ALT) {
    result += QStringLiteral("ALT+");
  }
  if (trigger.mods & GHOSTTY_MODS_SUPER) {
    result += QStringLiteral("LOGO+");
  }
  return result + QString::fromLatin1(name.data());
}

}  // namespace qhostty
