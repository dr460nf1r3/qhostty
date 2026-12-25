#include "ConfigReader.h"
#include "DBusApplication.h"
#include "GhosttyApp.h"
#include "GhosttyConfig.h"
#include "KRunnerPlugin.h"
#include "LaunchRequest.h"
#include "Presets.h"
#include "SingleInstance.h"
#include "SystemdIntegration.h"
#include "TerminalAccessible.h"
#include "TerminalWidget.h"

#include <QAccessible>
#include <QApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDialog>
#include <QDir>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QOpenGLContext>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QTranslator>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include <unistd.h>

#include <ghostty_ext.h>

namespace {
struct AppIdentity {
  QString appId = QStringLiteral("io.github.dr460nf1r3.qhostty");
  QByteArray instanceName = "qhostty";
  // Empty means the language of the system.
  QString language;
};

// The rules of GApplication IDs, which GTK Ghostty uses for class.
bool validAppId(const QString& id) {
  static const QRegularExpression pattern(QStringLiteral(
      "^[A-Za-z_-][A-Za-z0-9_-]*(\\.[A-Za-z_-][A-Za-z0-9_-]*)+$"));
  return id.size() <= 255 && pattern.match(id).hasMatch();
}

// The options that must be known before QApplication starts.
AppIdentity readAppIdentity() {
  AppIdentity identity;
  const GhosttyConfig config = GhosttyConfig::load();
  if (const QByteArrayView value =
          qhostty::configText(config.handle(), "class");
      !value.isNull()) {
    const QString appId = QString::fromUtf8(value);
    if (validAppId(appId)) {
      identity.appId = appId;
    } else {
      qWarning().noquote() << "Ignoring invalid class" << appId;
    }
  }
  if (const QByteArrayView value =
          qhostty::configText(config.handle(), "x11-instance-name");
      !value.isEmpty()) {
    identity.instanceName = value.toByteArray();
  }
  identity.language =
      QString::fromUtf8(qhostty::configText(config.handle(), "language"));
  return identity;
}

// Arguments after -e belong to the command.
bool helpRequested(int argc, char** argv) {
  for (int index = 2; index < argc; ++index) {
    if (std::strcmp(argv[index], "-e") == 0) {
      return false;
    }
    if (std::strcmp(argv[index], "--help") == 0 ||
        std::strcmp(argv[index], "-h") == 0) {
      return true;
    }
  }
  return false;
}

// Removes the option --preset, which Ghostty does not know, and returns its
// name. It is null without the option, and empty if the name is missing.
QString takePreset(int& argc, char** argv) {
  constexpr const char* option = "--preset";
  const std::size_t length = std::strlen(option);
  QString result;
  int kept = 1;
  int index = 1;
  for (; index < argc; ++index) {
    const char* argument = argv[index];
    // The command of the user can have the same option.
    if (std::strcmp(argument, "-e") == 0 || std::strcmp(argument, "--") == 0) {
      break;
    }
    if (std::strncmp(argument, option, length) == 0 &&
        argument[length] == '=') {
      result = QString::fromLocal8Bit(argument + length + 1);
    } else if (std::strcmp(argument, option) == 0) {
      result = index + 1 < argc ? QString::fromLocal8Bit(argv[++index])
                                : QStringLiteral("");
    } else {
      argv[kept++] = argv[index];
    }
  }
  for (; index < argc; ++index) {
    argv[kept++] = argv[index];
  }
  argc = kept;
  argv[argc] = nullptr;
  return result;
}

// The folder in which a launcher starts Qhostty, for example "Open Terminal"
// in Dolphin. Ghostty itself then uses the home folder.
QByteArray launchFolder(ghostty_config_t config) {
  const bool configured = ghostty_config_has_working_directory(config);
  const QString folder = QDir::currentPath();
  const bool useFolder = !configured && isatty(STDIN_FILENO) == 0 &&
                         QCoreApplication::arguments().size() == 1 &&
                         folder != QDir::homePath() &&
                         folder != QDir::rootPath();
  return useFolder ? folder.toUtf8() : QByteArray();
}

constexpr auto newSplitUsage =
    "Usage: qhostty +new-split [OPTION]... [-e COMMAND...]\n"
    "\n"
    "Splits a terminal of the running Qhostty.\n"
    "\n"
    "  --direction=right|down|left|up  Where the new terminal goes. The\n"
    "                                  default is right.\n"
    "  --surface-id=ID                 The terminal to split. The default is\n"
    "                                  $GHOSTTY_SURFACE_ID, which is the\n"
    "                                  terminal that runs this command, else\n"
    "                                  the active terminal.\n"
    "  --preset=NAME                   Uses the command and the folder of a\n"
    "                                  preset.\n"
    "  --working-directory=FOLDER\n"
    "  --command=COMMAND\n"
    "  --initial-input=TEXT\n"
    "  --font-size=SIZE\n"
    "  --wait-after-command\n";
}  // namespace

int main(int argc, char** argv) {
  SystemdIntegration::takeNotifySocket();

  // Ghostty's own handlers for these actions do not support embedded apps.
  // They print only the help.
  // Ghostty does not have this action, so it has no help either.
  if (argc > 1 && std::strcmp(argv[1], "+new-split") == 0 &&
      helpRequested(argc, argv)) {
    std::fputs(newSplitUsage, stdout);
    return EXIT_SUCCESS;
  }
  std::optional<LaunchRequest::Action> openAction = std::nullopt;
  if (argc > 1 && !helpRequested(argc, argv)) {
    openAction =
        LaunchRequest::actionFromArgument(QString::fromLocal8Bit(argv[1]));
  }
  if (openAction) {
    for (int index = 1; index < argc; ++index) {
      argv[index] = argv[index + 1];
    }
    --argc;
  }
  const QString preset = takePreset(argc, argv);
  if (preset.isEmpty() && !preset.isNull()) {
    std::fputs("--preset needs the name of a preset.\n", stderr);
    return EXIT_FAILURE;
  }
  // Ghostty does not know the link either.
  QString sshLink;
  if (openAction == LaunchRequest::Action::OpenSsh) {
    if (argc != 2) {
      std::fputs("Usage: qhostty +open-ssh ssh://[user@]host[:port]\n", stderr);
      return EXIT_FAILURE;
    }
    sshLink = QString::fromLocal8Bit(argv[1]);
    argv[1] = nullptr;
    argc = 1;
  }

  // X11 session managers start Qhostty with "-session id". Qt needs these
  // arguments, but Ghostty does not know them.
  std::vector<char*> ghosttyArguments(argv, argv + argc);
  if (const auto session =
          std::find_if(ghosttyArguments.begin(), ghosttyArguments.end(),
                       [](const char* argument) {
                         return std::strcmp(argument, "-session") == 0;
                       });
      std::distance(session, ghosttyArguments.end()) >= 2) {
    ghosttyArguments.erase(session, session + 2);
  }
  ghosttyArguments.push_back(nullptr);

  if (ghostty_init(ghosttyArguments.size() - 1, ghosttyArguments.data()) != 0) {
    return EXIT_FAILURE;
  }
  ghostty_cli_try_action();

  const AppIdentity identity = readAppIdentity();
  // Qt uses this for the instance name of WM_CLASS on X11.
  qputenv("RESOURCE_NAME", identity.instanceName);
  // libghostty must not keep the libc environment array, which setenv and
  // unsetenv change.
  ghostty_sync_environ();

  QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

  QSurfaceFormat::setDefaultFormat(TerminalWidget::surfaceFormat());

  if (!identity.language.isEmpty()) {
    const QLocale locale(identity.language);
    if (locale == QLocale::c()) {
      qWarning().noquote() << "Ignoring unknown language" << identity.language;
    } else {
      QLocale::setDefault(locale);
    }
  }

  QApplication application(argc, argv);
  QAccessible::installFactory(qhostty::terminalAccessibleFactory);
  QTranslator qtTranslator;
  if (qtTranslator.load(QLocale(), QStringLiteral("qtbase"),
                        QStringLiteral("_"),
                        QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
    QCoreApplication::installTranslator(&qtTranslator);
  }
  QTranslator translator;
  if (translator.load(QLocale(), QStringLiteral("qhostty"), QStringLiteral("_"),
                      QStringLiteral(":/i18n"))) {
    QCoreApplication::installTranslator(&translator);
  }
  // The application name is the class of WM_CLASS on X11, and the desktop
  // file name is the Wayland app ID and the D-Bus name.
  QCoreApplication::setApplicationName(identity.appId);
  QGuiApplication::setApplicationDisplayName(QStringLiteral("Qhostty"));
  QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
  QCoreApplication::setOrganizationName(QStringLiteral("dr460nf1r3"));
  QCoreApplication::setOrganizationDomain(
      QStringLiteral("dr460nf1r3.github.io"));
  QApplication::setDesktopFileName(identity.appId);
  QIcon bundledIcon;
  for (const int size : {16, 22, 32, 48, 64, 128, 256, 512}) {
    bundledIcon.addFile(QStringLiteral(":/icons/qhostty-%1.png").arg(size),
                        QSize(size, size));
  }
  QApplication::setWindowIcon(QIcon::fromTheme(
      QStringLiteral("io.github.dr460nf1r3.qhostty"), bundledIcon));

  QString runtimeDirectory =
      QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  if (runtimeDirectory.isEmpty()) {
    runtimeDirectory = QDir::tempPath();
  }
  // Each class runs its own instance, as in GTK Ghostty.
  QByteArray endpointIdentity = identity.appId.toUtf8() + ".v1";
#if defined(Q_OS_LINUX)
  endpointIdentity += ':' + QByteArray::number(geteuid());
#endif
  endpointIdentity += ':' + qgetenv("XDG_SESSION_ID");
  endpointIdentity += ':' + qgetenv("WAYLAND_DISPLAY");
  endpointIdentity += ':' + qgetenv("DISPLAY");
  const QByteArray endpointHash =
      QCryptographicHash::hash(endpointIdentity, QCryptographicHash::Sha256)
          .toHex()
          .left(24);
  SingleInstance instance(QDir(runtimeDirectory)
                              .filePath(QStringLiteral("qhostty-") +
                                        QString::fromLatin1(endpointHash)));
  QStringList arguments = application.arguments();
  if (openAction) {
    arguments.insert(1, LaunchRequest::argumentFor(*openAction));
  }
  if (!preset.isNull()) {
    if (!qhostty::findPreset(preset)) {
      std::fprintf(stderr, "There is no preset \"%s\".\n",
                   qUtf8Printable(preset));
      return EXIT_FAILURE;
    }
    arguments.insert(openAction ? 2 : 1, QStringLiteral("--preset=") + preset);
  }
  if (openAction == LaunchRequest::Action::NewSplit) {
    // An explicit ID comes later, so it wins.
    if (const QString id = qEnvironmentVariable("GHOSTTY_SURFACE_ID");
        !id.isEmpty()) {
      arguments.insert(2, QStringLiteral("--surface-id=") + id);
    }
    if (!LaunchRequest::parse(arguments, QDir::currentPath()).valid) {
      std::fputs(newSplitUsage, stderr);
      return EXIT_FAILURE;
    }
  }
  if (!sshLink.isEmpty()) {
    arguments.append(sshLink);
  }
  const SingleInstance::StartResult instanceResult =
      instance.start(arguments, QDir::currentPath());
  if (instanceResult == SingleInstance::StartResult::Forwarded) {
    return EXIT_SUCCESS;
  }
  if (instanceResult == SingleInstance::StartResult::Failed) {
    qCritical().noquote() << "Unable to start Qhostty:"
                          << instance.errorString();
    return EXIT_FAILURE;
  }
  if (openAction == LaunchRequest::Action::NewSplit) {
    std::fputs("Qhostty is not running, so there is nothing to split.\n",
               stderr);
    return EXIT_FAILURE;
  }

  GhosttyApp ghostty;
  if (!ghostty.initialize()) {
    return EXIT_FAILURE;
  }

  QObject::connect(&instance, &SingleInstance::activationRequested, &ghostty,
                   &GhosttyApp::activate);

  SystemdIntegration systemd;
  QObject::connect(&systemd, &SystemdIntegration::reloadRequested, &ghostty,
                   [&ghostty] {
                     SystemdIntegration::notifyReloading();
                     ghostty.reloadConfig();
                     SystemdIntegration::notifyReady();
                   });

  auto* dbus = new DBusApplication(&ghostty);
  if (!dbus->registerOnSessionBus(QGuiApplication::desktopFileName())) {
    qInfo("D-Bus activation is unavailable");
  }

  auto* runner = new qhostty::KRunnerPlugin(&ghostty);
  if (!runner->registerOnSessionBus()) {
    qInfo("The KRunner plugin is unavailable");
  }

  // The systemd service starts without a window and waits for activation.
  const bool initialWindow =
      openAction == LaunchRequest::Action::NewWindow ||
      openAction == LaunchRequest::Action::NewTab ||
      qhostty::configValue<bool>(ghostty.config(), "initial-window")
          .value_or(true);
  if (openAction == LaunchRequest::Action::Settings) {
    ghostty.showSettings();
  } else if (openAction == LaunchRequest::Action::OpenSsh) {
    const QDialog* question = ghostty.openSshLink(sshLink);
    if (question == nullptr) {
      return EXIT_FAILURE;
    }
    QObject::connect(question, &QDialog::rejected, &ghostty, [&ghostty] {
      if (ghostty.windows().isEmpty()) {
        QCoreApplication::quit();
      }
    });
  } else if (openAction == LaunchRequest::Action::ToggleQuickTerminal) {
    ghostty.toggleQuickTerminal();
  } else if (!preset.isNull()) {
    ghostty.activate(arguments, QDir::currentPath());
  } else if (const QByteArray folder = launchFolder(ghostty.config());
             initialWindow && !folder.isEmpty()) {
    ghostty_surface_config_s config = ghostty_surface_config_new();
    config.working_directory = folder.constData();
    ghostty.createWindow(&config);
  } else if (initialWindow && application.arguments().size() == 1) {
    ghostty.openFirstWindow();
  } else if (initialWindow) {
    ghostty.createWindow();
  }
  SystemdIntegration::notifyReady();

  return application.exec();
}
