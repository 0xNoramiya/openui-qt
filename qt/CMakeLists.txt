# SPDX-License-Identifier: MIT

qt_add_library(openui_qt STATIC)
add_library(openui::qt ALIAS openui_qt)

set(OPENUI_QT_HEADERS
  include/openui/qt/bridge.h
  include/openui/qt/icons.h
  include/openui/qt/library.h
  include/openui/qt/node.h
  include/openui/qt/renderer.h
  include/openui/qt/tools.h
  include/openui/qt/util.h)

file(GLOB OPENUI_COMPONENT_QML CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/components/*.qml)
file(GLOB OPENUI_PRIVATE_QML CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/private/*.qml qml/private/*.js)
set_source_files_properties(qml/Theme.qml qml/DefaultLibrary.qml qml/ChatLibrary.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(f ${OPENUI_COMPONENT_QML} ${OPENUI_PRIVATE_QML} qml/Theme.qml qml/DefaultLibrary.qml qml/ChatLibrary.qml)
  string(REGEX REPLACE "^qml/" "" alias ${f})
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${alias})
endforeach()
# Delegates are loaded by URL from the library, not instantiated as module types.
foreach(f ${OPENUI_COMPONENT_QML})
  set_source_files_properties(${f} PROPERTIES QT_QML_INTERNAL_TYPE TRUE)
endforeach()

set_source_files_properties(${PROJECT_SOURCE_DIR}/library/openui.json PROPERTIES QT_RESOURCE_ALIAS library/openui.json)
set_source_files_properties(${PROJECT_SOURCE_DIR}/library/openui-chat.json PROPERTIES QT_RESOURCE_ALIAS library/openui-chat.json)
set_source_files_properties(fonts/InterVariable.ttf PROPERTIES QT_RESOURCE_ALIAS fonts/InterVariable.ttf)
set_source_files_properties(fonts/InterVariable-Italic.ttf PROPERTIES QT_RESOURCE_ALIAS fonts/InterVariable-Italic.ttf)
set_source_files_properties(${PROJECT_SOURCE_DIR}/library/lucide.json PROPERTIES QT_RESOURCE_ALIAS library/lucide.json)

qt_add_qml_module(openui_qt
  URI OpenUI
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  PLUGIN_TARGET openui_qtplugin
  OUTPUT_TARGETS openui_qt_extra_targets
  OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/OpenUI
  SOURCES
    ${OPENUI_QT_HEADERS}
    src/bridge.cpp
    src/icons.cpp
    src/library.cpp
    src/node.cpp
    src/renderer.cpp
    src/tools.cpp
    src/util.cpp
  QML_FILES
    qml/Theme.qml
    qml/DefaultLibrary.qml
    qml/ChatLibrary.qml
    ${OPENUI_PRIVATE_QML}
    ${OPENUI_COMPONENT_QML}
  RESOURCES
    ${PROJECT_SOURCE_DIR}/library/openui.json
    ${PROJECT_SOURCE_DIR}/library/openui-chat.json
    ${PROJECT_SOURCE_DIR}/library/lucide.json
    fonts/InterVariable.ttf
    fonts/InterVariable-Italic.ttf
  DEPENDENCIES QtQuick QtQuick.Controls QtQuick.Layouts QtQuick.Shapes
)

target_include_directories(openui_qt PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
# qmltyperegistrar includes the headers by file name.
target_include_directories(openui_qt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include/openui/qt)
target_link_libraries(openui_qt PUBLIC openui::core Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network)
# Generated moc/qmlcache sources are not ours: warnings only, errors for our sources.
openui_set_warnings(openui_qt QT)

set_target_properties(openui_qt PROPERTIES EXPORT_NAME qt)
set_target_properties(openui_qtplugin PROPERTIES EXPORT_NAME qtplugin)
add_library(openui::qtplugin ALIAS openui_qtplugin)

# find_package(OpenUIQt): link openui::qt and openui::qtplugin, then Q_IMPORT_QML_PLUGIN(OpenUIPlugin).
# The module is static: its QML, fonts, icons and library specs are compiled into resources, which
# live in the object libraries Qt lists in openui_qt_extra_targets.
include(GNUInstallDirs)
install(TARGETS openui_qt openui_qtplugin ${openui_qt_extra_targets} EXPORT OpenUIQtTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  OBJECTS DESTINATION ${CMAKE_INSTALL_LIBDIR}/openui-objects)
install(DIRECTORY include/openui DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
