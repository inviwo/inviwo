ivw_module(WebGPUQt)

enable_language(OBJCXX)
find_package(Qt6 REQUIRED COMPONENTS Gui Widgets)
find_library(QUARTZ_CORE_FRAMEWORK QuartzCore REQUIRED)
find_library(COCOA_FRAMEWORK Cocoa REQUIRED)

set(HEADER_FILES
    include/inviwo/webgpuqt/webgpuqtmodule.h
    include/inviwo/webgpuqt/webgpuqtmoduledefine.h
)
ivw_group("Header Files" ${HEADER_FILES})
set(SOURCE_FILES
    src/webgpuqtmodule.cpp
)
ivw_group("Source Files" ${SOURCE_FILES})
ivw_create_module(${SOURCE_FILES} ${HEADER_FILES})
target_sources(inviwo-module-webgpuqt PRIVATE src/metallayer.mm)
set_source_files_properties(src/metallayer.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
target_link_libraries(inviwo-module-webgpuqt PRIVATE
    Qt6::Gui Qt6::Widgets ${QUARTZ_CORE_FRAMEWORK} ${COCOA_FRAMEWORK})
ivw_deploy_qt(inviwo-module-webgpuqt)

if(IVW_TEST_INTEGRATION_TESTS)
    find_package(GTest CONFIG REQUIRED)
    set(test_name inviwo-integrationtests-webgpuqt)
    add_executable(${test_name} tests/integrationtests/canvas-test.cpp)
    target_link_libraries(${test_name} PRIVATE inviwo-module-webgpuqt
        Qt6::Widgets GTest::gtest)
    if(IVW_MODULE_OPENGLQT)
        target_compile_definitions(${test_name} PRIVATE IVW_TEST_WEBGPU_GLQT)
        target_link_libraries(${test_name} PRIVATE inviwo::module::openglqt)
    endif()
    if(IVW_MODULE_BASEWEBGPU AND IVW_MODULE_PNG)
        target_compile_definitions(${test_name} PRIVATE IVW_TEST_WEBGPU_EXPORT)
        target_link_libraries(${test_name} PRIVATE inviwo::module::basewebgpu inviwo::module::png)
    endif()
    set_target_properties(${test_name} PROPERTIES FOLDER integrationtests)
    ivw_define_standard_definitions(${test_name} ${test_name})
    ivw_define_standard_properties(${test_name})
    add_test(NAME ${test_name} COMMAND ${test_name})
    set(hidpi_test inviwo-integrationtests-highdpi-webgpuqt)
    add_test(NAME ${hidpi_test} COMMAND ${test_name})
    set_tests_properties(${test_name} ${hidpi_test} PROPERTIES RUN_SERIAL TRUE)
    if(TARGET Qt6::QCocoaIntegrationPlugin)
        set_tests_properties(${test_name} ${hidpi_test} PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QCocoaIntegrationPlugin>")
    endif()
    set_property(TEST ${hidpi_test} APPEND PROPERTY ENVIRONMENT "QT_SCALE_FACTOR=2")
endif()
