# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.21)
project(openui-qt VERSION 0.1.0 LANGUAGES CXX DESCRIPTION "Native Qt Quick renderer for OpenUI Lang")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPENUI_BUILD_QT "Build the Qt bridge and the OpenUI QML module" ON)
option(OPENUI_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(OPENUI_BUILD_EXAMPLES "Build the examples" ${PROJECT_IS_TOP_LEVEL})
option(OPENUI_BUILD_CLI "Build the openui-parse CLI" ${PROJECT_IS_TOP_LEVEL})
option(OPENUI_BUILD_BENCH "Build the benchmarks" OFF)
option(OPENUI_FUZZ "Build libFuzzer targets (clang only)" OFF)
option(OPENUI_SANITIZE "Build with ASan and UBSan" OFF)
option(OPENUI_WERROR "Treat warnings as errors" ${PROJECT_IS_TOP_LEVEL})

include(cmake/Warnings.cmake)

# Parsing, materializing and evaluating recurse once per level of nesting. Windows gives a main
# thread 1 MiB of stack where Linux and macOS give 8 MiB; this project's programs get 8 MiB
# everywhere (docs/SPEC_NOTES.md D19). Only this project's own executables: not a parent's.
if(MSVC)
  string(APPEND CMAKE_EXE_LINKER_FLAGS " /STACK:8388608")
endif()

if(OPENUI_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(OPENUI_BUILD_QT)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Network)
  qt_standard_project_setup(REQUIRES 6.8)
endif()

add_subdirectory(core)
if(OPENUI_BUILD_CLI)
  add_subdirectory(cli)
endif()
if(OPENUI_BUILD_QT)
  add_subdirectory(qt)
endif()
if(OPENUI_BUILD_TESTS)
  enable_testing()
  add_subdirectory(core/tests)
  if(OPENUI_BUILD_QT)
    add_subdirectory(qt/tests)
  endif()
endif()
if(OPENUI_BUILD_EXAMPLES AND OPENUI_BUILD_QT)
  add_subdirectory(examples)
elseif(OPENUI_BUILD_TESTS AND OPENUI_BUILD_QT)
  # Their tests (custom_native_item, chat_record) run even without the examples.
  add_subdirectory(examples/chat)
  add_subdirectory(examples/custom-item)
endif()
if(OPENUI_BUILD_BENCH)
  add_subdirectory(bench)
endif()
if(OPENUI_FUZZ)
  add_subdirectory(fuzz)
endif()

# ── Install and package: find_package(OpenUIQt) gives openui::core (and openui::qt, openui::qtplugin) ──
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(EXPORT OpenUIQtTargets NAMESPACE openui:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/OpenUIQt)
configure_package_config_file(cmake/OpenUIQtConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/OpenUIQtConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/OpenUIQt)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/OpenUIQtConfigVersion.cmake COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/OpenUIQtConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/OpenUIQtConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/OpenUIQt)
