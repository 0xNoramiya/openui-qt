# SPDX-License-Identifier: MIT
qt_add_executable(openui-minimal main.cpp)
qt_add_qml_module(openui-minimal URI Minimal VERSION 1.0 QML_FILES Main.qml)
target_link_libraries(openui-minimal PRIVATE openui_qt openui_qtplugin Qt6::Quick)

set_target_properties(openui-minimal PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
install(TARGETS openui-minimal BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
