#pragma once

#include <QByteArray>
#include <QTemporaryDir>
#include <QtTest>

#include <ghostty_ext.h>

// The configuration that the text sets. The caller frees it.
[[nodiscard]] ghostty_config_t configFromText(const QByteArray& contents);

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
