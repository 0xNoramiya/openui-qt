# SPDX-License-Identifier: MIT
# A C++ QQuickItem drawn with the scene graph, registered as an OpenUI component.
find_package(Qt6 REQUIRED COMPONENTS Quick ShaderTools)

# The item, its delegate and its shaders: the CustomItem QML module, used by the app and the test.
# (Its target name must not match the app's once "-" becomes "_": rcc names resources after targets.)
qt_add_library(openui_image_viewport STATIC imageviewport.h imageviewport.cpp)
qt_add_qml_module(openui_image_viewport URI CustomItem VERSION 1.0 QML_FILES ImageViewportDelegate.qml
  OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/CustomItem)
qt_add_shaders(openui_image_viewport "openui_image_viewport_shaders"
  BATCHABLE  # the scene graph batches materials: it needs the batchable vertex shader variant
  PREFIX "/qt/qml/CustomItem"
  FILES shaders/viewport.vert shaders/viewport.frag)
target_link_libraries(openui_image_viewport PUBLIC openui_qt Qt6::Quick)
target_include_directories(openui_image_viewport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
openui_set_warnings(openui_image_viewport QT)

if(OPENUI_BUILD_EXAMPLES)
  qt_add_executable(openui-custom-item main.cpp demo_program.h)
  qt_add_qml_module(openui-custom-item URI CustomItemApp VERSION 1.0 QML_FILES Main.qml)
  target_link_libraries(openui-custom-item PRIVATE openui_image_viewport openui_image_viewportplugin openui_qt
                                                   openui_qtplugin Qt6::Quick)
  openui_set_warnings(openui-custom-item QT)
  set_target_properties(openui-custom-item PROPERTIES MACOSX_BUNDLE TRUE WIN32_EXECUTABLE TRUE)
  install(TARGETS openui-custom-item BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(OPENUI_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test QuickTest)
  qt_add_executable(tst_custom_item tests/tst_custom_item.cpp demo_program.h)
  qt_add_qml_module(tst_custom_item URI CustomItemTest VERSION 1.0 QML_FILES tests/Main.qml)
  target_link_libraries(tst_custom_item PRIVATE openui_image_viewport openui_image_viewportplugin openui_qt
                                                openui_qtplugin Qt6::Quick Qt6::Test Qt6::QuickTest
                                                Qt6::GuiPrivate)  # rhi/qshader.h, to inspect the baked shaders
  openui_set_warnings(tst_custom_item QT)
  add_test(NAME custom_native_item COMMAND tst_custom_item)
  set_tests_properties(custom_native_item PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # The shader's pixels, on a GPU scene graph: Xvfb with Mesa's OpenGL where xvfb-run exists.
  find_program(OPENUI_XVFB_RUN xvfb-run)
  if(OPENUI_XVFB_RUN)
    add_test(NAME custom_native_item_gpu
             COMMAND ${OPENUI_XVFB_RUN} -a -s "-screen 0 1280x1024x24" $<TARGET_FILE:tst_custom_item> rendersOnTheGpu)
    set_tests_properties(custom_native_item_gpu PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;OPENUI_EXPECT_GPU=1")
  endif()
endif()
