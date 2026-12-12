# SPDX-License-Identifier: MIT
set(OPENUI_SPEC_FIXTURES "${PROJECT_SOURCE_DIR}/conformance/fixtures/1.0" CACHE PATH "spec/fixtures/1.0 of the OpenUI repo")

add_executable(openui-fixtures fixtures_runner.cpp)
target_link_libraries(openui-fixtures PRIVATE openui::core)
openui_set_warnings(openui-fixtures)
add_test(NAME conformance_fixtures COMMAND openui-fixtures ${OPENUI_SPEC_FIXTURES})

add_executable(openui-signature-check signature_check.cpp)
target_link_libraries(openui-signature-check PRIVATE openui::core)
openui_set_warnings(openui-signature-check)
add_test(NAME signature_from_schema COMMAND openui-signature-check ${PROJECT_SOURCE_DIR}/library/openui.json)
add_test(NAME signature_from_schema_chat COMMAND openui-signature-check ${PROJECT_SOURCE_DIR}/library/openui-chat.json)

# Unit tests: ports of lang-core's vitest suites (see core/tests/unit/*_test.cpp).
file(GLOB OPENUI_UNIT_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/unit/*_test.cpp)
add_executable(openui-unit-tests unit/main.cpp ${OPENUI_UNIT_TESTS})
target_link_libraries(openui-unit-tests PRIVATE openui::core)
target_include_directories(openui-unit-tests PRIVATE ${PROJECT_SOURCE_DIR}/core/src)
openui_set_warnings(openui-unit-tests)
add_test(NAME unit_tests COMMAND openui-unit-tests)
# The limits tests hang or exhaust memory if a budget regresses: fail fast instead.
set_tests_properties(unit_tests PROPERTIES TIMEOUT 300)
