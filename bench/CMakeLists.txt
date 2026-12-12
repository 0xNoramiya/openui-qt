# SPDX-License-Identifier: MIT
add_executable(openui-bench bench_stream.cpp)
target_link_libraries(openui-bench PRIVATE openui::core)
target_compile_definitions(openui-bench PRIVATE OPENUI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
openui_set_warnings(openui-bench)
