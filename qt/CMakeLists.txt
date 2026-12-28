cmake_minimum_required(VERSION 3.25)
project(qhostty VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The KPart shares the process with a host application, which can have
# classes with the same names.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
  Core
  DBus
  Gui
  LinguistTools
  Network
  OpenGL
  OpenGLWidgets
  PrintSupport
  Widgets
)
qt_standard_project_setup(REQUIRES 6.5)

find_package(OpenGL REQUIRED COMPONENTS EGL)
option(QHOSTTY_GENERIC_WAYLAND_BLUR
  "Blur through ext-background-effect-v1 without KDE Frameworks. Uses Qt private API, so the build works only with the exact Qt version it was built with."
  ON)
option(QHOSTTY_LAYER_SHELL
  "Place the quick terminal on Wayland with LayerShellQt. Without it, the compositor decides where the quick terminal is."
  ON)
if(QHOSTTY_LAYER_SHELL)
  find_package(LayerShellQt 6.6)
  if(NOT LayerShellQt_FOUND)
    message(FATAL_ERROR
      "The quick terminal needs LayerShellQt 6.6 on Wayland. Install it, or set QHOSTTY_LAYER_SHELL=OFF to build without it.")
  endif()
endif()
find_package(Qt6 6.5 QUIET COMPONENTS Multimedia)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XkbCommon REQUIRED IMPORTED_TARGET xkbcommon xkbcommon-x11)
pkg_check_modules(WaylandClient REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(Xcb REQUIRED IMPORTED_TARGET xcb)
find_package(KF6WindowSystem QUIET)
find_package(KF6GlobalAccel QUIET)
find_package(KF6KIO QUIET)
find_package(KF6Config QUIET)
find_package(KF6ColorScheme QUIET)
find_package(KF6Notifications QUIET)
find_package(KF6Parts QUIET)
find_package(KF6Purpose QUIET)
find_package(PlasmaActivities QUIET)

include(cmake/Ghostty.cmake)

set(QHOSTTY_ABOUT_VERSION "${QHOSTTY_VERSION}")
if(NOT QHOSTTY_ABOUT_VERSION)
  execute_process(
    COMMAND git describe --tags --match "*-qhostty*" --always
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE QHOSTTY_ABOUT_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
endif()
set_source_files_properties(src/AboutDialog.cpp PROPERTIES
  COMPILE_DEFINITIONS "QHOSTTY_VERSION=\"${QHOSTTY_ABOUT_VERSION}\"")

qt_add_library(qhostty_frontend STATIC
  src/BackgroundBlur.h
  src/BindingActions.cpp
  src/BindingActions.h
  src/AboutDialog.cpp
  src/AboutDialog.h
  src/ActivityTracker.cpp
  src/ActivityTracker.h
  src/CgroupScope.cpp
  src/CgroupScope.h
  src/CellGrid.cpp
  src/CellGrid.h
  src/ClipboardBridge.cpp
  src/ClipboardBridge.h
  src/ClipboardPreview.cpp
  src/ClosedItems.cpp
  src/ClosedItems.h
  src/CloseQuestion.cpp
  src/CloseQuestion.h
  src/CommandNotification.cpp
  src/CommandNotification.h
  src/ConfigErrorDialog.cpp
  src/ConfigErrorDialog.h
  src/ConfigReader.h
  src/ClipboardPreview.h
  src/CommandPalette.cpp
  src/CommandPalette.h
  src/DBusApplication.cpp
  src/DBusApplication.h
  src/DesktopColors.cpp
  src/DesktopColors.h
  src/DesktopConfig.cpp
  src/DesktopConfig.h
  src/DragMime.h
  src/DropText.cpp
  src/DropText.h
  src/EmbeddedTabs.cpp
  src/EmbeddedTabs.h
  src/OverlayStyle.cpp
  src/OverlayStyle.h
  src/PanelBackground.cpp
  src/PanelBackground.h
  src/FileDrop.cpp
  src/FileDrop.h
  src/FileLocation.cpp
  src/FileLocation.h
  src/FramePresenter.cpp
  src/FramePresenter.h
  src/GhosttyApp.cpp
  src/GhosttyApp.h
  src/GhosttyConfig.cpp
  src/GhosttyConfig.h
  src/OwnConfig.cpp
  src/OwnConfig.h
  src/GlobalMenu.cpp
  src/GlobalMenu.h
  src/ActivationToken.cpp
  src/ActivationToken.h
  src/GlobalShortcuts.cpp
  src/GlobalShortcuts.h
  src/ImagePreview.cpp
  src/ImagePreview.h
  src/PortalShortcuts.cpp
  src/PortalShortcuts.h
  src/ShortcutTranslation.cpp
  src/ShortcutTranslation.h
  src/InputCoordinates.cpp
  src/InputCoordinates.h
  src/InspectorWindow.cpp
  src/InspectorWindow.h
  src/KeyboardLayout.cpp
  src/KeyboardLayout.h
  src/KeyEventTranslation.cpp
  src/KeyEventTranslation.h
  src/KRunnerPlugin.cpp
  src/KRunnerPlugin.h
  src/LaunchRequest.cpp
  src/LaunchRequest.h
  src/LimitedDownload.cpp
  src/LimitedDownload.h
  src/TextPicker.cpp
  src/TextPicker.h
  src/ScreenTexts.cpp
  src/ScreenTexts.h
  src/TextLimit.h
  src/TextPatterns.cpp
  src/TextPatterns.h
  src/TextPatternsDialog.cpp
  src/TextPatternsDialog.h
  src/RowsDialog.cpp
  src/RowsDialog.h
  src/TabSearch.cpp
  src/TabSearch.h
  src/ListKeys.h
  src/LayoutDialog.cpp
  src/LayoutDialog.h
  src/Layouts.cpp
  src/Layouts.h
  src/LauncherProgress.cpp
  src/LauncherProgress.h
  src/MainWindow.cpp
  src/MainWindow.h
  src/MouseCursor.cpp
  src/MouseCursor.h
  src/NotificationBackend.h
  src/Notifications.cpp
  src/Notifications.h
  src/OpenWith.cpp
  src/OpenWith.h
  src/OutputMonitor.cpp
  src/OutputMonitor.h
  src/OutputMenu.cpp
  src/OutputMenu.h
  src/Places.cpp
  src/Places.h
  src/PresetDialog.cpp
  src/PresetDialog.h
  src/Presets.cpp
  src/Presets.h
  src/ProgramStatus.cpp
  src/ProgramStatus.h
  src/QuickTerminal.cpp
  src/QuickTerminal.h
  src/QuickTerminalDialogs.cpp
  src/QuickTerminalDialogs.h
  src/QuitTimer.cpp
  src/QuitTimer.h
  src/RecentTabSwitcher.cpp
  src/RecentTabSwitcher.h
  src/RowButtons.cpp
  src/RowButtons.h
  src/SearchBar.cpp
  src/SearchBar.h
  src/SearchPopup.cpp
  src/SearchPopup.h
  src/SessionManager.cpp
  src/SessionManager.h
  src/SessionStore.cpp
  src/SessionStore.h
  src/SettingsArray.h
  src/ShareMenu.cpp
  src/ShareMenu.h
  src/SingleInstance.cpp
  src/SingleInstance.h
  src/SleepInhibitor.cpp
  src/SleepInhibitor.h
  src/SplitHandle.cpp
  src/SplitHandle.h
  src/SplitPane.cpp
  src/SplitPane.h
  src/SplitTree.cpp
  src/SplitTree.h
  src/SshHosts.cpp
  src/SshHosts.h
  src/SshLink.cpp
  src/SshLink.h
  src/SystemdIntegration.cpp
  src/SystemdIntegration.h
  src/TabBar.cpp
  src/TabBar.h
  src/TabColors.cpp
  src/TabColors.h
  src/TabColorRules.cpp
  src/TabColorRules.h
  src/CommandOptions.cpp
  src/CommandOptions.h
  src/ContainerRuntime.cpp
  src/ContainerRuntime.h
  src/Containers.cpp
  src/Containers.h
  src/FilledMenu.h
  src/TabColorRulesDialog.cpp
  src/TabColorRulesDialog.h
  src/TabSet.cpp
  src/TabSet.h
  src/TabOverview.cpp
  src/TabOverview.h
  src/TabTitle.cpp
  src/TabTitle.h
  src/TabTitleDialog.cpp
  src/TabTitleDialog.h
  src/TerminalAccessible.cpp
  src/TerminalAccessible.h
  src/TerminalAccessibleText.cpp
  src/TerminalAccessibleText.h
  src/TerminalContextMenu.cpp
  src/TerminalContextMenu.h
  src/TerminalOverlays.cpp
  src/TerminalOverlays.h
  src/TerminalProcess.cpp
  src/TerminalProcess.h
  src/TerminalStart.cpp
  src/TerminalStart.h
  src/TerminalTab.cpp
  src/TerminalTab.h
  src/TerminalText.cpp
  src/TerminalText.h
  src/TerminalWidget.cpp
  src/TerminalWidget.h
  src/Toast.cpp
  src/Toast.h
  src/TouchInput.cpp
  src/TouchInput.h
  src/UpdateCheck.cpp
  src/UpdateCheck.h
  src/WebShortcuts.cpp
  src/WebShortcuts.h
  src/settings/ConfigFile.cpp
  src/settings/ConfigFile.h
  src/settings/ConfigSchema.cpp
  src/settings/ConfigSchema.h
  src/settings/ConfigStore.cpp
  src/settings/ConfigStore.h
  src/settings/ConfigValues.cpp
  src/settings/ConfigValues.h
  src/settings/OptionEditor.cpp
  src/settings/OptionEditor.h
  src/settings/SettingsHints.cpp
  src/settings/SettingsHints.h
  src/settings/SettingsPages.cpp
  src/settings/SettingsPages.h
  src/settings/SettingsWindow.cpp
  src/settings/SettingsWindow.h
  src/settings/Shaders.cpp
  src/settings/Shaders.h
  src/settings/editors/BasicEditors.cpp
  src/settings/editors/BasicEditors.h
  src/settings/editors/FontFamilyEditor.cpp
  src/settings/editors/FontFamilyEditor.h
  src/settings/editors/FontStyleEditor.cpp
  src/settings/editors/FontStyleEditor.h
  src/settings/editors/KeybindEditor.cpp
  src/settings/editors/KeybindEditor.h
  src/settings/editors/KeybindText.cpp
  src/settings/editors/KeybindText.h
  src/settings/editors/PaletteEditor.cpp
  src/settings/editors/PaletteEditor.h
  src/settings/editors/ShaderEditor.cpp
  src/settings/editors/ShaderEditor.h
  src/settings/editors/ThemeEditor.cpp
  src/settings/editors/ThemeEditor.h
  src/settings/editors/ValueEditor.cpp
  src/settings/editors/ValueEditor.h
)
# The description of all config options, generated from Config.zig.
set_source_files_properties("${GHOSTTY_CONFIG_SCHEMA}" PROPERTIES
  GENERATED TRUE
  QT_RESOURCE_ALIAS config-schema.json)
qt_add_resources(qhostty_frontend qhostty_config_schema
  PREFIX /settings
  FILES "${GHOSTTY_CONFIG_SCHEMA}")
qt_add_resources(qhostty_frontend qhostty_settings_hints
  PREFIX /settings
  BASE settings
  FILES settings/hints.json settings/shaders.json)
add_dependencies(qhostty_frontend qhostty_libghostty)
target_include_directories(qhostty_frontend PUBLIC src)
target_compile_options(qhostty_frontend PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(qhostty_frontend PUBLIC
  Ghostty::Core
  Qt6::Core
  Qt6::DBus
  Qt6::Gui
  Qt6::Network
  Qt6::Widgets
  Qt6::OpenGL
  Qt6::OpenGLWidgets
  Qt6::PrintSupport
  OpenGL::EGL
)
target_link_libraries(qhostty_frontend PRIVATE
  PkgConfig::XkbCommon
  PkgConfig::WaylandClient
  PkgConfig::Xcb
)
if(TARGET Qt6::Multimedia)
  target_link_libraries(qhostty_frontend PRIVATE Qt6::Multimedia)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_HAS_MULTIMEDIA=1)
endif()
if(QHOSTTY_LAYER_SHELL)
  target_link_libraries(qhostty_frontend PRIVATE LayerShellQt::Interface)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_HAS_LAYER_SHELL=1)
endif()
if(TARGET KF6::WindowSystem)
  target_link_libraries(qhostty_frontend PRIVATE KF6::WindowSystem)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_HAS_KWINDOWSYSTEM=1)
endif()

# Background blur goes through KWindowSystem when it is available, because
# Qt styles such as Kvantum use it too and a surface can have only one blur
# object. Without it, Qhostty sets the KDE X11 blur property directly, and
# uses ext-background-effect-v1 on Wayland only with
# QHOSTTY_GENERIC_WAYLAND_BLUR.
if(TARGET KF6::WindowSystem)
  target_sources(qhostty_frontend PRIVATE src/BackgroundBlurKWindowSystem.cpp)
else()
  target_sources(qhostty_frontend PRIVATE src/BackgroundBlurX11.cpp)
endif()
if(QHOSTTY_GENERIC_WAYLAND_BLUR AND NOT TARGET KF6::WindowSystem)
  if(NOT TARGET Qt6::GuiPrivate)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
  endif()
  pkg_get_variable(WAYLAND_SCANNER_PATH wayland-scanner wayland_scanner)
  find_program(WAYLAND_SCANNER NAMES wayland-scanner
    HINTS "${WAYLAND_SCANNER_PATH}" REQUIRED)

  set(QHOSTTY_PROTOCOL_DIR "${CMAKE_CURRENT_BINARY_DIR}/protocols")
  set(QHOSTTY_BLUR_PROTOCOL
    "${CMAKE_CURRENT_SOURCE_DIR}/protocols/ext-background-effect-v1.xml")
  file(MAKE_DIRECTORY "${QHOSTTY_PROTOCOL_DIR}")
  add_custom_command(
    OUTPUT
      "${QHOSTTY_PROTOCOL_DIR}/ext-background-effect-v1-client-protocol.h"
      "${QHOSTTY_PROTOCOL_DIR}/ext-background-effect-v1-protocol.c"
    COMMAND "${WAYLAND_SCANNER}" client-header "${QHOSTTY_BLUR_PROTOCOL}"
      "${QHOSTTY_PROTOCOL_DIR}/ext-background-effect-v1-client-protocol.h"
    COMMAND "${WAYLAND_SCANNER}" private-code "${QHOSTTY_BLUR_PROTOCOL}"
      "${QHOSTTY_PROTOCOL_DIR}/ext-background-effect-v1-protocol.c"
    DEPENDS "${QHOSTTY_BLUR_PROTOCOL}"
    VERBATIM
  )
  target_sources(qhostty_frontend PRIVATE
    src/BackgroundBlurWayland.cpp
    "${QHOSTTY_PROTOCOL_DIR}/ext-background-effect-v1-client-protocol.h"
    "${QHOSTTY_PROTOCOL_DIR}/ext-background-effect-v1-protocol.c"
  )
  target_include_directories(qhostty_frontend PRIVATE
    "${QHOSTTY_PROTOCOL_DIR}")
  target_link_libraries(qhostty_frontend PRIVATE Qt6::GuiPrivate)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_GENERIC_WAYLAND_BLUR=1)
elseif(QHOSTTY_GENERIC_WAYLAND_BLUR)
  message(STATUS "QHOSTTY_GENERIC_WAYLAND_BLUR is ignored: KWindowSystem blurs")
endif()
# Tab colors from the KDE color scheme. Without it, from QPalette.
if(TARGET KF6::ColorScheme)
  target_link_libraries(qhostty_frontend PRIVATE KF6::ColorScheme)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_HAS_KCOLORSCHEME=1)
endif()
# KDE web shortcuts and "Open With" in the context menu.
if(TARGET KF6::KIOWidgets AND TARGET KF6::ConfigCore)
  target_link_libraries(qhostty_frontend PRIVATE
    KF6::KIOGui
    KF6::KIOWidgets
    KF6::ConfigCore)
  target_compile_definitions(qhostty_frontend PRIVATE QHOSTTY_HAS_KIO=1)
endif()
if(TARGET KF6::PurposeWidgets)
  target_link_libraries(qhostty_frontend PRIVATE KF6::PurposeWidgets)
  target_compile_definitions(qhostty_frontend PRIVATE QHOSTTY_HAS_PURPOSE=1)
endif()
if(TARGET Plasma::Activities)
  target_link_libraries(qhostty_frontend PRIVATE Plasma::Activities)
  target_compile_definitions(qhostty_frontend PRIVATE QHOSTTY_HAS_ACTIVITIES=1)
endif()
if(TARGET KF6::Notifications)
  target_sources(qhostty_frontend PRIVATE src/NotificationBackendKde.cpp)
  target_link_libraries(qhostty_frontend PRIVATE KF6::Notifications)
else()
  target_sources(qhostty_frontend PRIVATE src/NotificationBackendDBus.cpp)
endif()
if(TARGET KF6::GlobalAccel)
  target_link_libraries(qhostty_frontend PRIVATE KF6::GlobalAccel)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_HAS_GLOBAL_ACCEL=1)
endif()

qt_add_resources(QHOSTTY_RESOURCES resources/qhostty.qrc)
qt_add_executable(qhostty
  src/main.cpp
  ${QHOSTTY_RESOURCES}
)
target_compile_options(qhostty PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(qhostty PRIVATE qhostty_frontend)
qt_add_translations(qhostty_frontend
  TS_FILES translations/qhostty_de.ts
  RESOURCE_PREFIX /i18n
  LUPDATE_OPTIONS -no-obsolete -locations none
)
set_target_properties(qhostty PROPERTIES
  OUTPUT_NAME qhostty
  BUILD_RPATH "${GHOSTTY_PREFIX}/lib"
  INSTALL_RPATH "$ORIGIN/../lib/qhostty"
)

# The terminal for the panels of Dolphin and Kate. These load only the part
# of Konsole, so the folder QHOSTTY_PART_OVERRIDE_DIR has the part under that
# name. It is used only with QT_PLUGIN_PATH. See README.md.
if(TARGET KF6::Parts)
  set(QHOSTTY_QT_PLUGIN_DIR "${QT6_INSTALL_PLUGINS}" CACHE STRING
    "The folder of the Qt plugins, relative to the install prefix")
  set(QHOSTTY_PART_DIR "${QHOSTTY_QT_PLUGIN_DIR}/kf6/parts")
  # Nix passes an absolute CMAKE_INSTALL_LIBDIR.
  file(RELATIVE_PATH QHOSTTY_LIBDIR
    "${CMAKE_INSTALL_PREFIX}" "${CMAKE_INSTALL_FULL_LIBDIR}")
  set(QHOSTTY_PART_OVERRIDE_DIR
    "${QHOSTTY_LIBDIR}/qhostty/plugins/kf6/parts")
  file(RELATIVE_PATH QHOSTTY_PART_RPATH
    "/${QHOSTTY_PART_DIR}" "/${QHOSTTY_LIBDIR}/qhostty")
  file(RELATIVE_PATH QHOSTTY_PART_LINK
    "/${QHOSTTY_PART_OVERRIDE_DIR}" "/${QHOSTTY_PART_DIR}/qhosttypart.so")

  add_library(qhosttypart MODULE
    src/kpart/Part.cpp
    src/kpart/Part.h)
  target_compile_options(qhosttypart PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_definitions(qhosttypart PRIVATE
    QHOSTTY_RESOURCES_DIR="${CMAKE_INSTALL_FULL_DATADIR}/ghostty")
  target_link_libraries(qhosttypart PRIVATE qhostty_frontend KF6::Parts)
  # The loader can see the part under both paths.
  set_target_properties(qhosttypart PROPERTIES
    PREFIX ""
    BUILD_RPATH "${GHOSTTY_PREFIX}/lib"
    INSTALL_RPATH "$ORIGIN/${QHOSTTY_PART_RPATH};$ORIGIN/../../.."
  )
  install(TARGETS qhosttypart LIBRARY DESTINATION "${QHOSTTY_PART_DIR}")
  install(CODE "
    set(directory \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${QHOSTTY_PART_OVERRIDE_DIR}\")
    file(MAKE_DIRECTORY \"\${directory}\")
    file(CREATE_LINK \"${QHOSTTY_PART_LINK}\" \"\${directory}/konsolepart.so\" SYMBOLIC)
  ")
endif()

include(CTest)
if(BUILD_TESTING)
  find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

  # qhostty_add_test(<name> SOURCES <file>... [LIBRARIES <target>...])
  function(qhostty_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;LIBRARIES")
    set(target "qhostty_${name}_test")
    qt_add_executable(${target} ${arg_SOURCES})
    target_include_directories(${target} PRIVATE src)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(${target} PRIVATE
      ${arg_LIBRARIES}
      Qt6::Core
      Qt6::Test
    )
    set_target_properties(${target} PROPERTIES
      BUILD_RPATH "${GHOSTTY_PREFIX}/lib")
    add_test(NAME qhostty_${name} COMMAND ${target})
  endfunction()

  qhostty_add_test(keybind_text SOURCES
    tests/tst_KeybindText.cpp
    src/settings/editors/KeybindText.cpp
    src/settings/editors/KeybindText.h
  )
  qhostty_add_test(config_file SOURCES
    tests/tst_ConfigFile.cpp
    src/settings/ConfigFile.cpp
    src/settings/ConfigFile.h
  )
  qhostty_add_test(config_schema SOURCES
    tests/tst_ConfigSchema.cpp
    src/settings/ConfigSchema.cpp
    src/settings/ConfigSchema.h
    src/settings/SettingsHints.cpp
    src/settings/SettingsHints.h
    src/settings/SettingsPages.cpp
    src/settings/SettingsPages.h
  )
  add_dependencies(qhostty_config_schema_test qhostty_libghostty)
  qt_add_resources(qhostty_config_schema_test qhostty_test_config_schema
    PREFIX /settings
    FILES "${GHOSTTY_CONFIG_SCHEMA}")
  qt_add_resources(qhostty_config_schema_test qhostty_test_settings_hints
    PREFIX /settings
    BASE settings
    FILES settings/hints.json)
  qhostty_add_test(ssh_link SOURCES
    tests/tst_SshLink.cpp
    src/DropText.cpp
    src/DropText.h
    src/SshHosts.cpp
    src/SshHosts.h
    src/SshLink.cpp
    src/SshLink.h
    src/CommandOptions.cpp
    src/CommandOptions.h
  )
  qhostty_add_test(split_tree
    SOURCES
      tests/tst_SplitTree.cpp
      src/SplitTree.cpp
      src/SplitTree.h
    LIBRARIES
      Qt6::Widgets
  )
  set_tests_properties(qhostty_split_tree PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  qhostty_add_test(key_event_translation
    SOURCES
      tests/tst_KeyEventTranslation.cpp
      src/KeyEventTranslation.cpp
      src/KeyEventTranslation.h
      src/KeyboardLayout.cpp
      src/KeyboardLayout.h
    LIBRARIES
      Ghostty::Core
      Qt6::Gui
      PkgConfig::XkbCommon
      PkgConfig::WaylandClient
      PkgConfig::Xcb
  )
  add_dependencies(qhostty_key_event_translation_test qhostty_libghostty)
  qhostty_add_test(single_instance
    SOURCES
      tests/tst_SingleInstance.cpp
      src/SingleInstance.cpp
      src/SingleInstance.h
    LIBRARIES
      Qt6::Network
  )
  # These use the whole frontend.
  add_library(qhostty_test_support STATIC
    tests/TestSupport.cpp
    tests/TestSupport.h
  )
  target_link_libraries(qhostty_test_support PUBLIC
    qhostty_frontend
    Qt6::Test
  )
  qhostty_add_test(settings
    SOURCES
      tests/tst_Settings.cpp
    LIBRARIES
      Qt6::Network
      qhostty_test_support
  )
  set_tests_properties(qhostty_settings PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  qhostty_add_test(desktop
    SOURCES
      tests/tst_Desktop.cpp
    LIBRARIES
      qhostty_test_support
  )
  qhostty_add_test(containers
    SOURCES
      tests/tst_Containers.cpp
    LIBRARIES
      qhostty_test_support
  )
  set_tests_properties(qhostty_containers PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  qhostty_add_test(terminal_start
    SOURCES
      tests/tst_TerminalStart.cpp
    LIBRARIES
      qhostty_test_support
  )
  qhostty_add_test(tabs
    SOURCES
      tests/tst_Tabs.cpp
    LIBRARIES
      qhostty_test_support
  )
  qhostty_add_test(terminal
    SOURCES
      tests/tst_Terminal.cpp
    LIBRARIES
      qhostty_test_support
  )
  qhostty_add_test(window_actions
    SOURCES
      tests/tst_WindowActions.cpp
    LIBRARIES
      Qt6::Network
      qhostty_test_support
  )
  set_tests_properties(
    qhostty_desktop qhostty_tabs qhostty_terminal qhostty_window_actions
    PROPERTIES
      ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QHOSTTY_DISABLE_GLOBAL_SHORTCUTS=1")
endif()

set(QHOSTTY_APP_ID "io.github.dr460nf1r3.qhostty")

install(TARGETS qhostty RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES "${GHOSTTY_SHARED}"
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/qhostty"
  RENAME "libghostty.so"
)
# The shell completions of the qhostty command.
install(FILES "${GHOSTTY_PREFIX}/share/bash-completion/completions/qhostty"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/bash-completion/completions")
install(FILES "${GHOSTTY_PREFIX}/share/zsh/site-functions/_qhostty"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/zsh/site-functions")
install(FILES "${GHOSTTY_PREFIX}/share/fish/vendor_completions.d/qhostty.fish"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d")

# The files that Ghostty packages also install: shell integration and
# themes (Ghostty finds them in share/ghostty next to the executable),
# terminfo, and the bat, Vim and Neovim syntax of the config format.
option(QHOSTTY_INSTALL_GHOSTTY_RESOURCES
  "Install the Ghostty shell integration, themes, terminfo and syntax files"
  ON)
if(QHOSTTY_INSTALL_GHOSTTY_RESOURCES)
  foreach(directory ghostty terminfo bat vim nvim)
    install(DIRECTORY "${GHOSTTY_PREFIX}/share/${directory}"
      DESTINATION "${CMAKE_INSTALL_DATADIR}")
  endforeach()
  # tic makes the short name a symbolic link, which the Zig build does not
  # install.
  install(CODE "
    set(terminfo \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/terminfo\")
    file(MAKE_DIRECTORY \"\${terminfo}/g\")
    file(CREATE_LINK ../x/xterm-ghostty \"\${terminfo}/g/ghostty\" SYMBOLIC)
  ")
endif()
install(FILES
  resources/linux/${QHOSTTY_APP_ID}.desktop
  resources/linux/${QHOSTTY_APP_ID}-ssh.desktop
  DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES resources/linux/${QHOSTTY_APP_ID}-runner.desktop
  DESTINATION "${CMAKE_INSTALL_DATADIR}/krunner/dbusplugins"
  RENAME "${QHOSTTY_APP_ID}.desktop")
# The name of the file is the component name of the notifications.
install(FILES resources/linux/${QHOSTTY_APP_ID}.notifyrc
  DESTINATION "${CMAKE_INSTALL_DATADIR}/knotifications6")

# The systemd user service and D-Bus activation start Qhostty in the
# background. See README.md.
set(QHOSTTY_EXECUTABLE "${CMAKE_INSTALL_FULL_BINDIR}/qhostty")
configure_file(resources/linux/systemd.service.in
  "${CMAKE_CURRENT_BINARY_DIR}/app-${QHOSTTY_APP_ID}.service" @ONLY)
configure_file(resources/linux/dbus.service.in
  "${CMAKE_CURRENT_BINARY_DIR}/${QHOSTTY_APP_ID}.service" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/app-${QHOSTTY_APP_ID}.service"
  DESTINATION "lib/systemd/user")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${QHOSTTY_APP_ID}.service"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/dbus-1/services")
install(FILES resources/linux/${QHOSTTY_APP_ID}.metainfo.xml
  DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
install(FILES resources/linux/${QHOSTTY_APP_ID}-servicemenu.desktop
  DESTINATION "${CMAKE_INSTALL_DATADIR}/kio/servicemenus"
  RENAME "${QHOSTTY_APP_ID}.desktop")
install(FILES resources/icons/qhostty.svg
  DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
  RENAME "${QHOSTTY_APP_ID}.svg")
foreach(size 16 22 32 48 64 128 256 512)
  install(FILES resources/icons/qhostty-${size}.png
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps"
    RENAME "${QHOSTTY_APP_ID}.png")
endforeach()

set(CPACK_GENERATOR TGZ)
set(CPACK_PACKAGE_FILE_NAME
  "qhostty-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
include(CPack)
