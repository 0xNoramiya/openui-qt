# SPDX-License-Identifier: MIT
qt_add_executable(openui-snapshot snapshot.cpp)
qt_add_qml_module(openui-snapshot
  URI OpenUI.Snapshot
  VERSION 1.0
  QML_FILES snapshot/Main.qml
  RESOURCE_PREFIX /qt/qml
  NO_RESOURCE_TARGET_PATH)
target_link_libraries(openui-snapshot PRIVATE openui_qt openui_qtplugin Qt6::Quick)
# QML profiling: qmlprofiler -o trace.qtd build/qt/tests/openui-snapshot --in …
target_compile_definitions(openui-snapshot PRIVATE QT_QML_DEBUG)
openui_set_warnings(openui-snapshot QT)

find_package(Qt6 REQUIRED COMPONENTS Test)
qt_add_executable(tst_identity tst_identity.cpp)
target_link_libraries(tst_identity PRIVATE openui_qt openui_qtplugin Qt6::Quick Qt6::Test)
# Reuses the snapshot harness's Main.qml (a Renderer with the default library).
qt_add_qml_module(tst_identity URI OpenUI.Snapshot VERSION 1.0 QML_FILES snapshot/Main.qml
  RESOURCE_PREFIX /qt/qml NO_RESOURCE_TARGET_PATH OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/identity_qml)
add_test(NAME qml_identity_stability COMMAND tst_identity)
set_tests_properties(qml_identity_stability PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_add_executable(tst_mcp tst_mcp.cpp)
target_link_libraries(tst_mcp PRIVATE openui_qt Qt6::Network Qt6::Test)
target_compile_definitions(tst_mcp PRIVATE OPENUI_MCP_SERVER="${CMAKE_CURRENT_SOURCE_DIR}/mcp_server.py")
add_test(NAME mcp_tools COMMAND tst_mcp)
set_tests_properties(mcp_tools PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
