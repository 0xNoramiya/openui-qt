# SPDX-License-Identifier: MIT
function(openui_set_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /wd4100)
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
