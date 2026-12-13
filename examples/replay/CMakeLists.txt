# SPDX-License-Identifier: MIT
qt_add_executable(openui-replay main.cpp capture.h capture.cpp)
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

if(OPENUI_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  # --capture end to end: the virtual clock, determinism, scaling and typing.
  qt_add_executable(tst_replay_capture tests/tst_replay_capture.cpp)
  target_link_libraries(tst_replay_capture PRIVATE Qt6::Gui Qt6::Test)
  openui_set_warnings(tst_replay_capture QT)
  target_compile_definitions(tst_replay_capture PRIVATE OPENUI_REPLAY_BIN="$<TARGET_FILE:openui-replay>")
  add_dependencies(tst_replay_capture openui-replay)
  add_test(NAME replay_capture COMMAND tst_replay_capture)
endif()
