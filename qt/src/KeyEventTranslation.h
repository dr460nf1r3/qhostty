#pragma once

#include <QByteArray>
#include <QString>
#include <Qt>

#include <ghostty_ext.h>

#include <cstdint>

class QKeyEvent;

[[nodiscard]] uint32_t ghosttyUnshiftedCodepoint(const QKeyEvent& event);
[[nodiscard]] QByteArray ghosttyKeyText(const QKeyEvent& event,
                                        uint32_t unshiftedCodepoint);
[[nodiscard]] bool ghosttyShouldSendKeyRelease(const QKeyEvent& event);
[[nodiscard]] ghostty_input_key_e ghosttyLogicalKey(const QKeyEvent& event);
[[nodiscard]] ghostty_input_mods_e ghosttyModifiers(
    Qt::KeyboardModifiers modifiers);
// Also tells left modifier keys from right ones.
[[nodiscard]] ghostty_input_mods_e ghosttyModifiers(const QKeyEvent& event);
[[nodiscard]] ghostty_input_mouse_button_e ghosttyMouseButton(
    Qt::MouseButton button);
// The text for a step of a key sequence, for example "Ctrl+A".
[[nodiscard]] QString ghosttyTriggerText(
    const ghostty_input_trigger_s& trigger);
