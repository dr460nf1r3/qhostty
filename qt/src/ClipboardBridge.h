#pragma once

#include <QObject>
#include <QString>

#include <ghostty_ext.h>

#include <functional>

class QMessageBox;
class TerminalWidget;

// Handles the clipboard requests of a terminal, and asks the user if Ghostty
// wants a confirmation.
class ClipboardBridge final : public QObject {
  Q_OBJECT

 public:
  // The terminal is also the parent.
  explicit ClipboardBridge(TerminalWidget* terminal);

  ghostty_clipboard_read_result_e read(ghostty_clipboard_e location,
                                       void* state,
                                       const char* const* mimes,
                                       size_t mimeCount,
                                       bool list);
  // Completes or denies the request later.
  void confirmRead(const ghostty_clipboard_confirm_s* confirm,
                   void* state,
                   ghostty_clipboard_request_e request);
  void write(ghostty_clipboard_e location,
             const ghostty_clipboard_content_s* contents,
             size_t count,
             bool confirm);

 private:
  [[nodiscard]] QMessageBox* createQuestion(const QString& operation,
                                            const QString& text);

  TerminalWidget* m_terminal;
  // Ghostty asks for a confirmation during the current read.
  bool m_askedForPaste = false;
};
