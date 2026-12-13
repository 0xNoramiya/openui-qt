# SPDX-License-Identifier: MIT
if(OPENUI_BUILD_EXAMPLES)
  qt_add_executable(openui-chat main.cpp chatclient.h chatclient.cpp)
  qt_add_qml_module(openui-chat URI Chat VERSION 1.0 QML_FILES Main.qml Message.qml SOURCES chatclient.h chatclient.cpp)
  target_link_libraries(openui-chat PRIVATE openui_qt openui_qtplugin Qt6::Quick Qt6::QuickControls2 Qt6::Network)

  set_target_properties(openui-chat PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
  install(TARGETS openui-chat BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(OPENUI_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  # --record: every chunk and its timing, against a local SSE server.
  qt_add_executable(tst_chat_record tests/tst_chat_record.cpp chatclient.h chatclient.cpp)
  target_include_directories(tst_chat_record PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(tst_chat_record PRIVATE Qt6::Qml Qt6::Network Qt6::Test)
  openui_set_warnings(tst_chat_record QT)
  if(TARGET openui-chat)
    # The app end to end: --send, --record and --quit-after-reply against the same local server.
    target_compile_definitions(tst_chat_record PRIVATE OPENUI_CHAT_BIN="$<TARGET_FILE:openui-chat>")
    add_dependencies(tst_chat_record openui-chat)
  endif()
  add_test(NAME chat_record COMMAND tst_chat_record)
endif()
