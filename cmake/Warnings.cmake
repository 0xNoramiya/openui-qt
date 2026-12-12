# SPDX-License-Identifier: MIT
# openui_set_warnings(<target> [QT]): QT marks a target that compiles against Qt headers.
function(openui_set_warnings target)
  cmake_parse_arguments(ARG "QT" "" "" ${ARGN})
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /wd4100)
    # In Release, MSVC reports C4702 (unreachable code) inside Qt's QMetaType and QVariant
    # templates once they are inlined. It comes from code generation, so /external:W0 cannot
    # silence it there; it stays on for targets that do not use Qt.
    if(ARG_QT)
      target_compile_options(${target} PRIVATE /wd4702)
    endif()
    if(OPENUI_WERROR)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor
                                             -Wcast-align -Wunused -Woverloaded-virtual
                                             -Wimplicit-fallthrough)
    if(OPENUI_WERROR)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
    # GCC 12/13 report false positives on std::string concatenation at -O2 and up
    # (GCC bugs 105329, 105651); clang and Debug builds keep these checks.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 12)
      target_compile_options(${target} PRIVATE -Wno-array-bounds -Wno-stringop-overflow -Wno-restrict)
    endif()
    # With sanitizers, GCC reports maybe-uninitialized inside libstdc++ (std::regex, std::function).
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND OPENUI_SANITIZE)
      target_compile_options(${target} PRIVATE -Wno-maybe-uninitialized)
    endif()
    # GCC's -Wnull-dereference fires inside libstdc++ at -O2; clang's is precise.
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      target_compile_options(${target} PRIVATE -Wnull-dereference)
    endif()
  endif()
endfunction()
