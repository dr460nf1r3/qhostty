#pragma once

#include <QByteArray>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QtTest>

#include <ghostty_ext.h>

#include <functional>

class TerminalWidget;

// The configuration that the text sets. The caller frees it.
[[nodiscard]] ghostty_config_t configFromText(const QByteArray& contents);

// Sends the configuration that the text sets to the terminal, as Ghostty does.
[[nodiscard]] bool changeConfig(TerminalWidget* terminal,
                                const QByteArray& contents);

// Clicks the button in the modal question that opens next. Before that, `look`
// gets the question.
void answerNextQuestion(QMessageBox::StandardButton answer,
                        const std::function<void(const QMessageBox&)>& look);

// While it lives, new applications load this configuration.
class ConfigHome final {
  Q_DISABLE_COPY_MOVE(ConfigHome)

 public:
  explicit ConfigHome(const QByteArray& contents);
  ~ConfigHome();

  [[nodiscard]] bool isValid() const { return m_valid; }
  // Replaces the contents of the file.
  [[nodiscard]] bool write(const QByteArray& contents) const;

 private:
  QTemporaryDir m_directory;
  QByteArray m_previous;
  bool m_valid = false;
};

// Runs the tests of the object without the files of the user.
[[nodiscard]] int runTests(int argc, char** argv, QObject* (*create)());

#define QHOSTTY_TEST_MAIN(TestClass)                                           \
  int main(int argc, char** argv) {                                            \
    return runTests(argc, argv, []() -> QObject* { return new TestClass(); }); \
  }
