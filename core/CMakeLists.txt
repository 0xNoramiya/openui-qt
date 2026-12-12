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

# libc++ before LLVM 20 (Apple's included) has no std::from_chars for double; js.cpp then
# parses decimals with strtod_l in the "C" locale. OPENUI_FORCE_STRTOD tests that path elsewhere.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "${CMAKE_CXX20_STANDARD_COMPILE_OPTION}")
check_cxx_source_compiles([=[
#include <charconv>
int main() {
    double d = 0;
    const char s[] = "1.5";
    return std::from_chars(s, s + 3, d, std::chars_format::general).ec == std::errc{} ? 0 : 1;
}
]=] OPENUI_HAVE_FLOAT_FROM_CHARS)
unset(CMAKE_REQUIRED_FLAGS)
option(OPENUI_FORCE_STRTOD "Parse decimals with strtod_l even where std::from_chars handles double" OFF)
if(NOT OPENUI_HAVE_FLOAT_FROM_CHARS OR OPENUI_FORCE_STRTOD)
  target_compile_definitions(openui_core PRIVATE OPENUI_DECIMAL_STRTOD)
endif()

include(GNUInstallDirs)
install(TARGETS openui_core EXPORT OpenUIQtTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/openui DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
