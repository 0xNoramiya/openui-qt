# SPDX-License-Identifier: MIT
add_executable(openui-bench bench_stream.cpp)
target_link_libraries(openui-bench PRIVATE openui::core)
target_compile_definitions(openui-bench PRIVATE OPENUI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
openui_set_warnings(openui-bench)
# One quick pass, wherever the generator put the executable (Qt sets the runtime directory on Windows).
add_custom_target(openui-bench-run COMMAND openui-bench --repeat 1 USES_TERMINAL VERBATIM)
