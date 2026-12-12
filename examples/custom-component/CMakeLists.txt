# SPDX-License-Identifier: MIT
qt_add_executable(openui-custom-component main.cpp)
qt_add_qml_module(openui-custom-component URI CustomComponent VERSION 1.0
  QML_FILES Main.qml WeatherCard.qml StockTicker.qml)
target_link_libraries(openui-custom-component PRIVATE openui_qt openui_qtplugin Qt6::Quick Qt6::Concurrent)
find_package(Qt6 REQUIRED COMPONENTS Concurrent)

set_target_properties(openui-custom-component PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
install(TARGETS openui-custom-component BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
