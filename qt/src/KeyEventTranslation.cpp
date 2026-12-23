#include "KeyEventTranslation.h"

#include <QChar>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QString>
#include <QStringList>

#include "KeyboardLayout.h"

#include <xkbcommon/xkbcommon.h>

namespace {
// Returns the key without Shift in the active keyboard layout, as a Qt key.
// key() gives the shifted symbol, for example '"' for Shift+2 on a German
// layout.
int baseKey(const QKeyEvent& event) {
  const uint32_t codepoint = xkb_keysym_to_utf32(qhostty::baseKeysym(event));
  if (codepoint >= 0x20 && codepoint != 0x7f) {
    // Qt keys for letters are upper case.
    return static_cast<int>(QChar::toUpper(static_cast<char32_t>(codepoint)));
  }
  return event.key();
}

QString label(const char* text) {
  return QCoreApplication::translate("Keys", text);
}
}  // namespace

uint32_t ghosttyUnshiftedCodepoint(const QKeyEvent& event) {
  const int qtKey = baseKey(event);
  if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
    return static_cast<uint32_t>('a' + qtKey - Qt::Key_A);
  }
  if (qtKey >= 0x20 && qtKey < 0x01000000) {
    // Qt uses the upper case codepoint for letters such as Ä.
    return QChar::toLower(static_cast<char32_t>(qtKey));
  }
  return 0;
}

QByteArray ghosttyKeyText(const QKeyEvent& event, uint32_t unshiftedCodepoint) {
  QByteArray text = event.text().toUtf8();
  if (!event.modifiers().testFlag(Qt::ControlModifier) || text.size() != 1 ||
      unshiftedCodepoint < 0x20) {
    return text;
  }

  const auto byte = static_cast<unsigned char>(text.front());
  if (byte >= 0x20 && byte != 0x7f) {
    return text;
  }

  char32_t codepoint = static_cast<char32_t>(unshiftedCodepoint);
  if (event.modifiers().testFlag(Qt::ShiftModifier) && codepoint >= U'a' &&
      codepoint <= U'z') {
    codepoint = codepoint - U'a' + U'A';
  }
  return QString::fromUcs4(&codepoint, 1).toUtf8();
}

bool ghosttyShouldSendKeyRelease(const QKeyEvent& event) {
  return !event.isAutoRepeat();
}

ghostty_input_key_e ghosttyLogicalKey(const QKeyEvent& event) {
  const int key = baseKey(event);
  if (key >= Qt::Key_A && key <= Qt::Key_Z) {
    return static_cast<ghostty_input_key_e>(GHOSTTY_KEY_A + key - Qt::Key_A);
  }
  if (key >= Qt::Key_0 && key <= Qt::Key_9) {
    return static_cast<ghostty_input_key_e>(GHOSTTY_KEY_DIGIT_0 + key -
                                            Qt::Key_0);
  }
  if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
    return static_cast<ghostty_input_key_e>(GHOSTTY_KEY_F1 + key - Qt::Key_F1);
  }

  switch (key) {
    case Qt::Key_Escape:
      return GHOSTTY_KEY_ESCAPE;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
      return GHOSTTY_KEY_TAB;
    case Qt::Key_Backspace:
      return GHOSTTY_KEY_BACKSPACE;
    case Qt::Key_Return:
      return GHOSTTY_KEY_ENTER;
    case Qt::Key_Enter:
      return GHOSTTY_KEY_NUMPAD_ENTER;
    case Qt::Key_Insert:
      return GHOSTTY_KEY_INSERT;
    case Qt::Key_Delete:
      return GHOSTTY_KEY_DELETE;
    case Qt::Key_Home:
      return GHOSTTY_KEY_HOME;
    case Qt::Key_End:
      return GHOSTTY_KEY_END;
    case Qt::Key_PageUp:
      return GHOSTTY_KEY_PAGE_UP;
    case Qt::Key_PageDown:
      return GHOSTTY_KEY_PAGE_DOWN;
    case Qt::Key_Left:
      return GHOSTTY_KEY_ARROW_LEFT;
    case Qt::Key_Right:
      return GHOSTTY_KEY_ARROW_RIGHT;
    case Qt::Key_Up:
      return GHOSTTY_KEY_ARROW_UP;
    case Qt::Key_Down:
      return GHOSTTY_KEY_ARROW_DOWN;
    case Qt::Key_Space:
      return GHOSTTY_KEY_SPACE;
    case Qt::Key_CapsLock:
      return GHOSTTY_KEY_CAPS_LOCK;
    case Qt::Key_NumLock:
      return GHOSTTY_KEY_NUM_LOCK;
    case Qt::Key_ScrollLock:
      return GHOSTTY_KEY_SCROLL_LOCK;
    case Qt::Key_Pause:
      return GHOSTTY_KEY_PAUSE;
    case Qt::Key_Print:
      return GHOSTTY_KEY_PRINT_SCREEN;
    case Qt::Key_Menu:
      return GHOSTTY_KEY_CONTEXT_MENU;
    default:
      return GHOSTTY_KEY_UNIDENTIFIED;
  }
}

ghostty_input_mods_e ghosttyModifiers(Qt::KeyboardModifiers keyboardModifiers) {
  int result = GHOSTTY_MODS_NONE;
  if (keyboardModifiers.testFlag(Qt::ShiftModifier)) {
    result |= GHOSTTY_MODS_SHIFT;
  }
  if (keyboardModifiers.testFlag(Qt::ControlModifier)) {
    result |= GHOSTTY_MODS_CTRL;
  }
  if (keyboardModifiers.testFlag(Qt::AltModifier)) {
    result |= GHOSTTY_MODS_ALT;
  }
  if (keyboardModifiers.testFlag(Qt::MetaModifier)) {
    result |= GHOSTTY_MODS_SUPER;
  }
  return static_cast<ghostty_input_mods_e>(result);
}

ghostty_input_mods_e ghosttyModifiers(const QKeyEvent& event) {
  // The evdev codes of the right modifier keys, plus 8.
  constexpr quint32 rightShift = 0x3e;
  constexpr quint32 rightCtrl = 0x69;
  constexpr quint32 rightAlt = 0x6c;
  constexpr quint32 rightSuper = 0x86;
  int result = ghosttyModifiers(event.modifiers());
  switch (event.nativeScanCode()) {
    case rightShift:
      result |= GHOSTTY_MODS_SHIFT_RIGHT;
      break;
    case rightCtrl:
      result |= GHOSTTY_MODS_CTRL_RIGHT;
      break;
    case rightAlt:
      result |= GHOSTTY_MODS_ALT_RIGHT;
      break;
    case rightSuper:
      result |= GHOSTTY_MODS_SUPER_RIGHT;
      break;
    default:
      break;
  }
  return static_cast<ghostty_input_mods_e>(result);
}

ghostty_input_mouse_button_e ghosttyMouseButton(Qt::MouseButton button) {
  switch (button) {
    case Qt::LeftButton:
      return GHOSTTY_MOUSE_LEFT;
    case Qt::RightButton:
      return GHOSTTY_MOUSE_RIGHT;
    case Qt::MiddleButton:
      return GHOSTTY_MOUSE_MIDDLE;
    case Qt::BackButton:
      return GHOSTTY_MOUSE_FOUR;
    case Qt::ForwardButton:
      return GHOSTTY_MOUSE_FIVE;
    case Qt::TaskButton:
      return GHOSTTY_MOUSE_SIX;
    case Qt::ExtraButton4:
      return GHOSTTY_MOUSE_SEVEN;
    case Qt::ExtraButton5:
      return GHOSTTY_MOUSE_EIGHT;
    case Qt::ExtraButton6:
      return GHOSTTY_MOUSE_NINE;
    case Qt::ExtraButton7:
      return GHOSTTY_MOUSE_TEN;
    case Qt::ExtraButton8:
      return GHOSTTY_MOUSE_ELEVEN;
    default:
      return GHOSTTY_MOUSE_UNKNOWN;
  }
}

QString ghosttyTriggerText(const ghostty_input_trigger_s& trigger) {
  QStringList parts;
  if (trigger.mods & GHOSTTY_MODS_CTRL) {
    parts.append(label(QT_TRANSLATE_NOOP("Keys", "Ctrl")));
  }
  if (trigger.mods & GHOSTTY_MODS_ALT) {
    parts.append(label(QT_TRANSLATE_NOOP("Keys", "Alt")));
  }
  if (trigger.mods & GHOSTTY_MODS_SHIFT) {
    parts.append(label(QT_TRANSLATE_NOOP("Keys", "Shift")));
  }
  if (trigger.mods & GHOSTTY_MODS_SUPER) {
    parts.append(label(QT_TRANSLATE_NOOP("Keys", "Meta")));
  }
  if (trigger.tag == GHOSTTY_TRIGGER_UNICODE) {
    const char32_t codepoint = static_cast<char32_t>(trigger.key.unicode);
    parts.append(QString::fromUcs4(&codepoint, 1));
  } else if (trigger.tag == GHOSTTY_TRIGGER_PHYSICAL) {
    const auto key = trigger.key.physical;
    if (key >= GHOSTTY_KEY_A && key <= GHOSTTY_KEY_Z) {
      parts.append(QChar(QLatin1Char('A').unicode() + key - GHOSTTY_KEY_A));
    } else if (key >= GHOSTTY_KEY_DIGIT_0 && key <= GHOSTTY_KEY_DIGIT_9) {
      parts.append(
          QChar(QLatin1Char('0').unicode() + key - GHOSTTY_KEY_DIGIT_0));
    } else {
      parts.append(label(QT_TRANSLATE_NOOP("Keys", "Key %1"))
                       .arg(static_cast<int>(key)));
    }
  }
  return parts.join(u'+');
}
