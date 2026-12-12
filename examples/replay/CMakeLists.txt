# SPDX-License-Identifier: MIT
qt_add_executable(openui-replay main.cpp)
qt_add_qml_module(openui-replay URI Replay VERSION 1.0 QML_FILES Main.qml)
file(GLOB REPLAY_STREAMS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} ../streams/*)
foreach(f ${REPLAY_STREAMS})
  get_filename_component(n ${f} NAME)
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS streams/${n})
endforeach()
qt_add_resources(openui-replay replay_streams PREFIX / FILES ${REPLAY_STREAMS})
target_link_libraries(openui-replay PRIVATE openui_qt openui_qtplugin Qt6::Quick Qt6::QuickControls2)

set_target_properties(openui-replay PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
install(TARGETS openui-replay BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
