# SPDX-License-Identifier: MIT
add_executable(openui-parse main.cpp)
target_link_libraries(openui-parse PRIVATE openui::core)
openui_set_warnings(openui-parse)
install(TARGETS openui-parse RUNTIME DESTINATION bin)

add_executable(openui-prompt prompt_main.cpp)
target_link_libraries(openui-prompt PRIVATE openui::core)
openui_set_warnings(openui-prompt)
install(TARGETS openui-prompt RUNTIME DESTINATION bin)
