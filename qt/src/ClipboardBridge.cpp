#include "ClipboardBridge.h"

#include "ClipboardPreview.h"
#include "ConfigReader.h"
#include "MainWindow.h"
#include "TerminalWidget.h"

#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QList>
#include <QMessageBox>
#include <QMimeData>

#include <algorithm>
#include <vector>

namespace {

// The bits of app-notifications.
constexpr unsigned clipboardCopyNotification = 1U << 0U;

// Owns the contents of a request, because Ghostty lends them only for one
// call.
struct ClipboardItem {
  QByteArray mime;
  QByteArray data;
};

QList<ClipboardItem> copyContents(const ghostty_clipboard_content_s* contents,
                                  size_t count) {
  QList<ClipboardItem> items;
  for (size_t index = 0; index < count; ++index) {
    const ghostty_clipboard_content_s& content = contents[index];
    if (content.mime != nullptr && content.data != nullptr) {
      items.append(
          {content.mime,
           QByteArray(content.data, static_cast<qsizetype>(content.len))});
    }
  }
  return items;
}

QString plainText(const QList<ClipboardItem>& items) {
  const auto found = std::find_if(
      items.cbegin(), items.cend(),
      [](const ClipboardItem& item) { return item.mime == "text/plain"; });
  return found == items.cend() ? QString() : QString::fromUtf8(found->data);
}

QClipboard::Mode clipboardMode(ghostty_clipboard_e location) {
  return location == GHOSTTY_CLIPBOARD_SELECTION ? QClipboard::Selection
                                                 : QClipboard::Clipboard;
}

void complete(ghostty_surface_t surface,
              void* state,
              const QList<ClipboardItem>& items,
              const QList<QByteArray>& available,
              bool remember) {
  std::vector<ghostty_clipboard_content_s> contents;
  for (const ClipboardItem& item : items) {
    contents.push_back({item.mime.constData(), item.data.constData(),
                        static_cast<size_t>(item.data.size())});
  }
  std::vector<const char*> types;
  for (const QByteArray& type : available) {
    types.push_back(type.constData());
  }
  ghostty_clipboard_complete_s result = {};
  result.contents = contents.data();
  result.contents_len = contents.size();
  result.available = types.data();
  result.available_len = types.size();
  result.confirmed = true;
  result.remember = remember;
  ghostty_surface_complete_clipboard_request(surface, &result, state);
}

// Returns false if there is nothing to write to.
bool writeItems(ghostty_clipboard_e location,
                const QList<ClipboardItem>& items) {
  QClipboard* clipboard = QGuiApplication::clipboard();
  if (location == GHOSTTY_CLIPBOARD_SELECTION &&
      !clipboard->supportsSelection()) {
    return false;
  }
  auto* mime = new QMimeData();
  for (const ClipboardItem& item : items) {
    if (item.mime == "text/plain") {
      mime->setText(QString::fromUtf8(item.data));
    } else if (item.mime == "text/html") {
      mime->setHtml(QString::fromUtf8(item.data));
    } else {
      mime->setData(QString::fromUtf8(item.mime), item.data);
    }
  }
  clipboard->setMimeData(mime, clipboardMode(location));
  return true;
}

void notifyWrite(const TerminalWidget* terminal,
                 ghostty_clipboard_e location,
                 const QList<ClipboardItem>& items) {
  const unsigned enabled =
      qhostty::configValue<unsigned>(terminal->config(), "app-notifications")
          .value_or(clipboardCopyNotification);
  auto* window = qobject_cast<MainWindow*>(terminal->window());
  // Only for the standard clipboard, as in GTK.
  if (window == nullptr || (enabled & clipboardCopyNotification) == 0 ||
      clipboardMode(location) != QClipboard::Clipboard) {
    return;
  }
  const bool cleared = std::all_of(
      items.cbegin(), items.cend(),
      [](const ClipboardItem& item) { return item.data.isEmpty(); });
  window->showToast(cleared ? ClipboardBridge::tr("Cleared clipboard")
                            : ClipboardBridge::tr("Copied to clipboard"));
}

}  // namespace

ClipboardBridge::ClipboardBridge(TerminalWidget* terminal)
    : QObject(terminal), m_terminal(terminal) {}

ghostty_clipboard_read_result_e ClipboardBridge::read(
    ghostty_clipboard_e location,
    void* state,
    const char* const* mimes,
    size_t mimeCount,
    bool list) {
  const ghostty_surface_t surface = m_terminal->surface();
  if (surface == nullptr) {
    return GHOSTTY_CLIPBOARD_READ_UNAVAILABLE;
  }

  QClipboard* clipboard = QGuiApplication::clipboard();
  if (location == GHOSTTY_CLIPBOARD_SELECTION &&
      !clipboard->supportsSelection()) {
    return GHOSTTY_CLIPBOARD_READ_UNSUPPORTED;
  }
  const QClipboard::Mode mode = clipboardMode(location);
  const QMimeData* mime = clipboard->mimeData(mode);
  if (mime == nullptr) {
    return GHOSTTY_CLIPBOARD_READ_UNAVAILABLE;
  }

  std::vector<QByteArray> types;
  std::vector<QByteArray> data;
  for (size_t index = 0; index < mimeCount; ++index) {
    const QByteArray type(mimes[index]);
    if (type == "text/plain") {
      if (mime->hasText()) {
        types.push_back(type);
        data.push_back(mime->text().toUtf8());
      }
    } else if (mime->hasFormat(QString::fromUtf8(type))) {
      types.push_back(type);
      data.push_back(mime->data(QString::fromUtf8(type)));
    }
  }

  std::vector<QByteArray> formats;
  if (list) {
    for (const QString& format : mime->formats()) {
      formats.push_back(format.toUtf8());
    }
    if (mime->hasText()) {
      formats.emplace_back("text/plain");
    }
  }
  if (data.empty() && formats.empty()) {
    return GHOSTTY_CLIPBOARD_READ_UNAVAILABLE;
  }

  std::vector<ghostty_clipboard_content_s> contents;
  for (size_t index = 0; index < data.size(); ++index) {
    contents.push_back({types[index].constData(), data[index].constData(),
                        static_cast<size_t>(data[index].size())});
  }
  std::vector<const char*> available;
  for (const QByteArray& format : formats) {
    available.push_back(format.constData());
  }

  ghostty_clipboard_complete_s complete = {};
  complete.contents = contents.data();
  complete.contents_len = contents.size();
  complete.available = available.data();
  complete.available_len = available.size();
  m_askedForPaste = false;
  ghostty_surface_complete_clipboard_request(surface, &complete, state);
  // Programs can also read the clipboard, but not during a user action.
  if (m_terminal->runsUserInput() && !m_askedForPaste && mime->hasText()) {
    m_terminal->sharePaste(mime->text());
  }
  return GHOSTTY_CLIPBOARD_READ_STARTED;
}

QMessageBox* ClipboardBridge::createQuestion(const QString& operation,
                                             const QString& text) {
  auto* box = new QMessageBox(
      QMessageBox::Question, tr("Clipboard confirmation"),
      operation + QStringLiteral("\n\n") + qhostty::clipboardPreview(text),
      QMessageBox::Yes | QMessageBox::No, m_terminal);
  box->setAttribute(Qt::WA_DeleteOnClose);
  // Never show the text as HTML.
  box->setTextFormat(Qt::PlainText);
  box->setDefaultButton(QMessageBox::No);
  // The end of the terminal answers with No, while the request still exists.
  connect(m_terminal, &TerminalWidget::surfaceClosing, box, &QDialog::reject);
  return box;
}

void ClipboardBridge::confirmRead(const ghostty_clipboard_confirm_s* confirm,
                                  void* state,
                                  ghostty_clipboard_request_e request) {
  if (m_terminal->surface() == nullptr) {
    return;
  }

  QString operation;
  switch (request) {
    case GHOSTTY_CLIPBOARD_REQUEST_PASTE:
      operation = tr("Paste clipboard contents into the terminal?");
      break;
    case GHOSTTY_CLIPBOARD_REQUEST_OSC_52_WRITE:
    case GHOSTTY_CLIPBOARD_REQUEST_KITTY_WRITE:
      operation = tr("Allow the terminal to write to the clipboard?");
      break;
    default:
      operation = tr("Allow the terminal to read the clipboard?");
      break;
  }
  if (confirm->name != nullptr) {
    operation =
        tr("Request from %1")
            .arg(qhostty::clipboardPreview(QString::fromUtf8(confirm->name))) +
        u'\n' + operation;
  }

  const QList<ClipboardItem> items =
      copyContents(confirm->contents, confirm->contents_len);
  QList<QByteArray> available;
  for (size_t index = 0; index < confirm->available_len; ++index) {
    available.append(confirm->available[index]);
  }

  const bool sharesPaste =
      request == GHOSTTY_CLIPBOARD_REQUEST_PASTE && m_terminal->runsUserInput();
  m_askedForPaste = true;
  QMessageBox* box = createQuestion(operation, plainText(items));
  if (confirm->can_remember) {
    box->setCheckBox(new QCheckBox(tr("Remember for this session")));
  }
  // The answer frees the request. If the terminal ends before the box is
  // deleted, the box finishes again.
  connect(
      box, &QMessageBox::finished, m_terminal,
      [terminal = m_terminal, box, state, items, available,
       sharesPaste](int answer) {
        if (answer != QMessageBox::Yes) {
          ghostty_surface_deny_clipboard_request(terminal->surface(), state);
          return;
        }
        const QCheckBox* remember = box->checkBox();
        complete(terminal->surface(), state, items, available,
                 remember != nullptr && remember->isChecked());
        if (sharesPaste) {
          terminal->shareText(plainText(items));
        }
      },
      Qt::SingleShotConnection);
  box->open();
}

void ClipboardBridge::write(ghostty_clipboard_e location,
                            const ghostty_clipboard_content_s* contents,
                            size_t count,
                            bool confirm) {
  if (contents == nullptr || count == 0) {
    return;
  }
  const QList<ClipboardItem> items = copyContents(contents, count);
  const auto writeNow = [terminal = m_terminal, location, items] {
    if (writeItems(location, items)) {
      notifyWrite(terminal, location, items);
    }
  };
  if (!confirm) {
    writeNow();
    return;
  }
  QMessageBox* box = createQuestion(
      tr("Allow the terminal to write to the clipboard?"), plainText(items));
  connect(box, &QMessageBox::finished, m_terminal, [writeNow](int answer) {
    if (answer == QMessageBox::Yes) {
      writeNow();
    }
  });
  box->open();
}
