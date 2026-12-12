# SPDX-License-Identifier: MIT
qt_add_executable(openui-chat main.cpp chatclient.h chatclient.cpp)
qt_add_qml_module(openui-chat URI Chat VERSION 1.0 QML_FILES Main.qml Message.qml SOURCES chatclient.h chatclient.cpp)
target_link_libraries(openui-chat PRIVATE openui_qt openui_qtplugin Qt6::Quick Qt6::QuickControls2 Qt6::Network)

set_target_properties(openui-chat PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
install(TARGETS openui-chat BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
