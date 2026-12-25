find_program(ZIG_EXECUTABLE zig REQUIRED)

get_filename_component(GHOSTTY_SOURCE_DIR
  "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(QHOSTTY_GHOSTTY_OPTIMIZE Debug CACHE STRING
  "Zig optimization mode used for Ghostty")
set(QHOSTTY_GHOSTTY_CPU baseline CACHE STRING
  "Zig CPU target used for Ghostty")
set(QHOSTTY_ZIG_SYSTEM_DIR "" CACHE PATH
  "Directory with fetched Zig packages for offline builds")
set(QHOSTTY_GHOSTTY_VERSION "" CACHE STRING
  "Ghostty version string for builds without Git metadata")

set(QHOSTTY_VERSION "" CACHE STRING
  "Qhostty version for the About window, for builds without Git metadata")

set(QHOSTTY_ZIG_EXTRA_ARGS)
if(QHOSTTY_ZIG_SYSTEM_DIR)
  list(APPEND QHOSTTY_ZIG_EXTRA_ARGS --system "${QHOSTTY_ZIG_SYSTEM_DIR}")
endif()
# Ghostty does not accept a tag such as 1.4.0-qhostty1 as its version.
set(GHOSTTY_VERSION "${QHOSTTY_GHOSTTY_VERSION}")
if(NOT GHOSTTY_VERSION)
  execute_process(
    COMMAND git tag --points-at HEAD "*-qhostty*"
    WORKING_DIRECTORY "${GHOSTTY_SOURCE_DIR}"
    OUTPUT_VARIABLE QHOSTTY_TAG
    ERROR_QUIET)
  if(QHOSTTY_TAG MATCHES "^v?([0-9]+\\.[0-9]+\\.[0-9]+)-qhostty")
    set(GHOSTTY_VERSION "${CMAKE_MATCH_1}")
  endif()
endif()
if(GHOSTTY_VERSION)
  list(APPEND QHOSTTY_ZIG_EXTRA_ARGS
    "-Dversion-string=${GHOSTTY_VERSION}")
endif()
set(GHOSTTY_PREFIX "${CMAKE_BINARY_DIR}/ghostty")
set(GHOSTTY_SHARED "${GHOSTTY_PREFIX}/lib/ghostty-internal.so")
set(GHOSTTY_SONAME "${GHOSTTY_PREFIX}/lib/libghostty.so")
set(GHOSTTY_STATIC "${GHOSTTY_PREFIX}/lib/ghostty-internal.a")
set(GHOSTTY_HEADER "${GHOSTTY_PREFIX}/include/ghostty.h")
set(GHOSTTY_EXT_HEADER "${GHOSTTY_PREFIX}/include/ghostty_ext.h")
set(GHOSTTY_CONFIG_SCHEMA "${GHOSTTY_PREFIX}/share/qhostty/config-schema.json")

file(MAKE_DIRECTORY "${GHOSTTY_PREFIX}/include")

add_custom_target(qhostty_libghostty
  COMMAND "${ZIG_EXECUTABLE}" build
    -Demit-lib-vt=false
    -Dapp-runtime=none
    -Drenderer=opengl
    -Demit-exe=false
    -Demit-docs=false
    -Demit-macos-app=false
    -Demit-xcframework=false
    # Qt loads the system copies of these libraries too. A second static
    # copy exports the same symbols, so calls and state mix between the two.
    -fsys=fontconfig
    -fno-sys=simdutf
    -fsys=freetype
    -fsys=harfbuzz
    -fsys=libpng
    -fsys=zlib
    "-Doptimize=${QHOSTTY_GHOSTTY_OPTIMIZE}"
    "-Dcpu=${QHOSTTY_GHOSTTY_CPU}"
    ${QHOSTTY_ZIG_EXTRA_ARGS}
    --prefix "${GHOSTTY_PREFIX}"
  COMMAND "${CMAKE_COMMAND}" -E create_symlink
    "ghostty-internal.so" "${GHOSTTY_SONAME}"
  WORKING_DIRECTORY "${GHOSTTY_SOURCE_DIR}"
  BYPRODUCTS
    "${GHOSTTY_SHARED}"
    "${GHOSTTY_SONAME}"
    "${GHOSTTY_STATIC}"
    "${GHOSTTY_HEADER}"
    "${GHOSTTY_EXT_HEADER}"
    "${GHOSTTY_CONFIG_SCHEMA}"
  USES_TERMINAL
  VERBATIM
)

add_library(qhostty_ghostty SHARED IMPORTED GLOBAL)
add_library(Ghostty::Core ALIAS qhostty_ghostty)
set_target_properties(qhostty_ghostty PROPERTIES
  IMPORTED_LOCATION "${GHOSTTY_SHARED}"
  INTERFACE_INCLUDE_DIRECTORIES "${GHOSTTY_PREFIX}/include"
)
add_dependencies(qhostty_ghostty qhostty_libghostty)
