# SPDX-License-Identifier: MIT
add_library(openui_core
  src/value.cpp
  src/js.cpp
  src/json.cpp
  src/syntax.cpp
  src/materialize.cpp
  src/parser.cpp
  src/evaluator.cpp
  src/errors.cpp
  src/edit.cpp
  src/form_validation.cpp
  src/prompt.cpp
  src/runtime_support.cpp
  src/query_manager.cpp
  src/message.cpp
  src/runtime.cpp
)
add_library(openui::core ALIAS openui_core)
target_include_directories(openui_core
  PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>
  PRIVATE src)
target_compile_features(openui_core PUBLIC cxx_std_20)
set_target_properties(openui_core PROPERTIES POSITION_INDEPENDENT_CODE ON EXPORT_NAME core)
openui_set_warnings(openui_core)

include(GNUInstallDirs)
install(TARGETS openui_core EXPORT OpenUIQtTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/openui DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
