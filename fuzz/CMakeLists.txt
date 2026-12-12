# SPDX-License-Identifier: MIT
# libFuzzer targets (clang). Configure with -DOPENUI_FUZZ=ON -DOPENUI_SANITIZE=ON -DOPENUI_BUILD_QT=OFF
# and CMAKE_CXX_COMPILER=clang++. Run: build/fuzz/fuzz_parse fuzz/corpus/parse -max_total_time=60
foreach(t parse stream message merge json runtime)
  add_executable(fuzz_${t} fuzz_${t}.cpp)
  target_link_libraries(fuzz_${t} PRIVATE openui::core)
  target_compile_options(fuzz_${t} PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzz_${t} PRIVATE -fsanitize=fuzzer)
  target_compile_definitions(fuzz_${t} PRIVATE OPENUI_LIBRARY_JSON="${PROJECT_SOURCE_DIR}/library/openui.json")
  target_include_directories(fuzz_${t} PRIVATE ${PROJECT_SOURCE_DIR}/core/src)
endforeach()
# The core itself is instrumented for coverage.
target_compile_options(openui_core PRIVATE -fsanitize=fuzzer-no-link)
