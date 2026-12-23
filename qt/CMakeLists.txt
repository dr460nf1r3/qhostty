cmake_minimum_required(VERSION 3.25)
project(qhostty VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
# The KPart shares the process with a host application, which can have
# classes with the same names.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core DBus Gui Network Widgets OpenGL OpenGLWidgets)
find_package(Qt6 6.5 REQUIRED COMPONENTS LinguistTools)
find_package(OpenGL REQUIRED COMPONENTS EGL)
option(QHOSTTY_GENERIC_WAYLAND_BLUR
  "Blur through ext-background-effect-v1 without KDE Frameworks. Uses Qt private API, so the build works only with the exact Qt version it was built with."
  ON)
find_package(Qt6 6.5 QUIET COMPONENTS Multimedia)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XkbCommon REQUIRED IMPORTED_TARGET xkbcommon xkbcommon-x11)
pkg_check_modules(WaylandClient REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(Xcb REQUIRED IMPORTED_TARGET xcb)
find_package(LayerShellQt QUIET)
find_package(KF6WindowSystem QUIET)
find_package(KF6GlobalAccel QUIET)
find_package(KF6KIO QUIET)
find_package(KF6Config QUIET)
find_package(KF6ColorScheme QUIET)
find_package(KF6Parts QUIET)

include(cmake/Ghostty.cmake)

qt_add_library(qhostty_frontend STATIC
  src/BackgroundBlur.h
  src/CgroupScope.cpp
  src/CgroupScope.h
  src/ClipboardPreview.cpp
  src/ClipboardPreview.h
  src/CommandPalette.cpp
  src/DBusApplication.cpp
  src/DBusApplication.h
  src/CommandPalette.h
  src/DropText.cpp
  src/DragMime.h
  src/DropText.h
  src/EmbeddedTabs.cpp
  src/EmbeddedTabs.h
  src/FileDrop.cpp
  src/FileDrop.h
  src/FramePresenter.cpp
  src/FramePresenter.h
  src/GhosttyApp.cpp
  src/GhosttyApp.h
  src/InspectorWindow.cpp
  src/InspectorWindow.h
  src/InputCoordinates.cpp
  src/InputCoordinates.h
  src/KeyEventTranslation.cpp
  src/KeyEventTranslation.h
  src/KeyboardLayout.cpp
  src/KeyboardLayout.h
  src/LauncherProgress.cpp
  src/LauncherProgress.h
  src/Notifications.cpp
  src/Notifications.h
  src/OutputMonitor.cpp
  src/OutputMonitor.h
  src/GlobalMenu.cpp
  src/GlobalMenu.h
  src/GlobalShortcuts.cpp
  src/GlobalShortcuts.h
  src/MainWindow.cpp
  src/MainWindow.h
  src/OpenWith.cpp
  src/OpenWith.h
  src/PresetDialog.cpp
  src/PresetDialog.h
  src/Presets.cpp
  src/Presets.h
  src/QuickTerminal.cpp
  src/QuickTerminal.h
  src/SessionStore.cpp
  src/SessionStore.h
  src/SingleInstance.cpp
  src/SingleInstance.h
  src/SplitAlgorithms.cpp
  src/SplitAlgorithms.h
  src/SystemdIntegration.cpp
  src/SystemdIntegration.h
  src/TabColors.cpp
  src/TabColors.h
  src/TabOverview.cpp
  src/TabOverview.h
  src/TerminalTab.cpp
  src/TerminalTab.h
  src/TerminalAccessible.cpp
  src/TerminalAccessible.h
  src/TerminalProcess.cpp
  src/TerminalProcess.h
  src/TerminalText.cpp
  src/TerminalText.h
  src/TerminalWidget.cpp
  src/TerminalWidget.h
  src/WebShortcuts.cpp
  src/WebShortcuts.h
  src/settings/ConfigFile.cpp
  src/settings/ConfigFile.h
  src/settings/ConfigSchema.cpp
  src/settings/ConfigSchema.h
  src/settings/ConfigValues.cpp
  src/settings/ConfigValues.h
  src/settings/OptionEditor.cpp
  src/settings/OptionEditor.h
  src/settings/SettingsWindow.cpp
  src/settings/SettingsWindow.h
  src/settings/editors/FontFamilyEditor.cpp
  src/settings/editors/FontFamilyEditor.h
  src/settings/editors/KeybindEditor.cpp
  src/settings/editors/KeybindEditor.h
  src/settings/editors/KeybindText.cpp
  src/settings/editors/KeybindText.h
  src/settings/editors/PaletteEditor.cpp
  src/settings/editors/PaletteEditor.h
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
  FILES settings/hints.json)
add_dependencies(qhostty_frontend qhostty_libghostty)
target_include_directories(qhostty_frontend PUBLIC src)
target_compile_features(qhostty_frontend PUBLIC cxx_std_20)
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
if(TARGET LayerShellQt::Interface)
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
if(TARGET KF6::GlobalAccel)
  target_link_libraries(qhostty_frontend PRIVATE KF6::GlobalAccel)
  target_compile_definitions(qhostty_frontend PRIVATE
    QHOSTTY_HAS_GLOBAL_ACCEL=1)
endif()

qt_add_executable(qhostty
  src/main.cpp
  resources/qhostty.qrc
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
  qt_add_executable(qhostty_keybind_text_test
    tests/tst_KeybindText.cpp
    src/settings/editors/KeybindText.cpp
    src/settings/editors/KeybindText.h
  )
  target_include_directories(qhostty_keybind_text_test PRIVATE src)
  target_compile_features(qhostty_keybind_text_test PRIVATE cxx_std_20)
  target_compile_options(qhostty_keybind_text_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_keybind_text_test PRIVATE
    Qt6::Core
    Qt6::Test
  )
  add_test(NAME qhostty_keybind_text
    COMMAND qhostty_keybind_text_test)

  qt_add_executable(qhostty_config_file_test
    tests/tst_ConfigFile.cpp
    src/settings/ConfigFile.cpp
    src/settings/ConfigFile.h
  )
  target_include_directories(qhostty_config_file_test PRIVATE src)
  target_compile_features(qhostty_config_file_test PRIVATE cxx_std_20)
  target_compile_options(qhostty_config_file_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_config_file_test PRIVATE
    Qt6::Core
    Qt6::Test
  )
  add_test(NAME qhostty_config_file
    COMMAND qhostty_config_file_test)

  qt_add_executable(qhostty_config_schema_test
    tests/tst_ConfigSchema.cpp
    src/settings/ConfigSchema.cpp
    src/settings/ConfigSchema.h
  )
  add_dependencies(qhostty_config_schema_test qhostty_libghostty)
  qt_add_resources(qhostty_config_schema_test qhostty_test_config_schema
    PREFIX /settings
    FILES "${GHOSTTY_CONFIG_SCHEMA}")
  target_include_directories(qhostty_config_schema_test PRIVATE src)
  target_compile_features(qhostty_config_schema_test PRIVATE cxx_std_20)
  target_compile_options(qhostty_config_schema_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_config_schema_test PRIVATE
    Qt6::Core
    Qt6::Test
  )
  add_test(NAME qhostty_config_schema
    COMMAND qhostty_config_schema_test)

  qt_add_executable(qhostty_split_algorithms_test
    tests/tst_SplitAlgorithms.cpp
    src/SplitAlgorithms.cpp
    src/SplitAlgorithms.h
  )
  add_dependencies(qhostty_split_algorithms_test qhostty_libghostty)
  target_include_directories(qhostty_split_algorithms_test PRIVATE
    src
    "${GHOSTTY_PREFIX}/include"
  )
  target_compile_features(qhostty_split_algorithms_test PRIVATE cxx_std_20)
  target_compile_options(qhostty_split_algorithms_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_split_algorithms_test PRIVATE
    Qt6::Core
    Qt6::Test
  )
  add_test(NAME qhostty_split_algorithms
    COMMAND qhostty_split_algorithms_test)

  qt_add_executable(qhostty_key_event_translation_test
    tests/tst_KeyEventTranslation.cpp
    src/KeyEventTranslation.cpp
    src/KeyEventTranslation.h
    src/KeyboardLayout.cpp
    src/KeyboardLayout.h
  )
  add_dependencies(qhostty_key_event_translation_test qhostty_libghostty)
  target_include_directories(qhostty_key_event_translation_test PRIVATE
    src
    "${GHOSTTY_PREFIX}/include"
  )
  target_compile_features(qhostty_key_event_translation_test PRIVATE cxx_std_20)
  target_compile_options(qhostty_key_event_translation_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_key_event_translation_test PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    PkgConfig::XkbCommon
    PkgConfig::WaylandClient
    PkgConfig::Xcb
  )
  add_test(NAME qhostty_key_event_translation
    COMMAND qhostty_key_event_translation_test)

  qt_add_executable(qhostty_window_actions_test
    tests/tst_WindowActions.cpp)
  target_compile_options(qhostty_window_actions_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_window_actions_test PRIVATE
    qhostty_frontend
    Qt6::Test
  )
  set_target_properties(qhostty_window_actions_test PROPERTIES
    BUILD_RPATH "${GHOSTTY_PREFIX}/lib")
  add_test(NAME qhostty_window_actions COMMAND qhostty_window_actions_test)
  set_tests_properties(qhostty_window_actions PROPERTIES
    ENVIRONMENT
      "QT_QPA_PLATFORM=offscreen;QHOSTTY_DISABLE_GLOBAL_SHORTCUTS=1")

  qt_add_executable(qhostty_single_instance_test
    tests/tst_SingleInstance.cpp
    src/SingleInstance.cpp
    src/SingleInstance.h
  )
  target_include_directories(qhostty_single_instance_test PRIVATE src)
  target_compile_features(qhostty_single_instance_test PRIVATE cxx_std_20)
  target_compile_options(qhostty_single_instance_test PRIVATE
    -Wall -Wextra -Wpedantic)
  target_link_libraries(qhostty_single_instance_test PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Test
  )
  add_test(NAME qhostty_single_instance COMMAND qhostty_single_instance_test)
endif()

include(GNUInstallDirs)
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
install(FILES resources/linux/${QHOSTTY_APP_ID}.desktop
  DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")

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
foreach(size 16 32 64 128 256 512)
  install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../images/gnome/${size}.png"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps"
    RENAME "${QHOSTTY_APP_ID}.png")
endforeach()
