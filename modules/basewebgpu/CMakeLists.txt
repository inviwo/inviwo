ivw_module(BaseWebGPU)

set(HEADER_FILES
    include/inviwo/basewebgpu/basewebgpumodule.h
    include/inviwo/basewebgpu/basewebgpumoduledefine.h
    include/inviwo/basewebgpu/processors/colorprocessors.h
    include/inviwo/basewebgpu/processors/imagegeometry.h
    include/inviwo/basewebgpu/processors/imageprocessors.h
    include/inviwo/basewebgpu/processors/meshprocessors.h
    include/inviwo/basewebgpu/processors/normalization.h
    include/inviwo/basewebgpu/processors/stencilprocessors.h
    include/inviwo/basewebgpu/processors/volumeprocessors.h
    include/inviwo/basewebgpu/shadersource.h
)
ivw_group("Header Files" ${HEADER_FILES})

set(SOURCE_FILES
    src/basewebgpumodule.cpp
    src/colorprocessors.cpp
    src/imagegeometry.cpp
    src/imageprocessors.cpp
    src/meshprocessors.cpp
    src/normalization.cpp
    src/shadersource.cpp
    src/stencilprocessors.cpp
    src/volumeprocessors.cpp
)
ivw_group("Source Files" ${SOURCE_FILES})

set(WGSL_FILES
    wgsl/analytic.wgsl
    wgsl/background.wgsl
    wgsl/binary.wgsl
    wgsl/cap.wgsl
    wgsl/color.wgsl
    wgsl/combine.wgsl
    wgsl/difference.wgsl
    wgsl/emptyview.wgsl
    wgsl/endpoints.wgsl
    wgsl/filter.wgsl
    wgsl/invert.wgsl
    wgsl/layer.wgsl
    wgsl/magnitude.wgsl
    wgsl/mesh.wgsl
    wgsl/mix.wgsl
    wgsl/normalize.wgsl
    wgsl/proxy.wgsl
    wgsl/raycasting.wgsl
    wgsl/resample.wgsl
    wgsl/slice.wgsl
    wgsl/splitter.wgsl
    wgsl/stencil.wgsl
)
source_group("WGSL" FILES ${WGSL_FILES})

ivw_add_unittest(
    tests/unittests/basewebgpu-unittest-main.cpp
    tests/unittests/colorprocessors-test.cpp
    tests/unittests/imagegeometry-test.cpp
    tests/unittests/imageprocessors-test.cpp
    tests/unittests/meshprocessors-test.cpp
    tests/unittests/regression-test.cpp
    tests/unittests/stencilprocessors-test.cpp
    tests/unittests/volumeprocessors-test.cpp
    tests/unittests/webgpufixture.h
)
ivw_create_module(${SOURCE_FILES} ${HEADER_FILES} ${WGSL_FILES})
target_sources(inviwo-module-basewebgpu PRIVATE src/renderutils.h)

if(TARGET inviwo-unittests-basewebgpu AND IVW_MODULE_PNG)
    target_link_libraries(inviwo-unittests-basewebgpu PRIVATE inviwo::module::png)
    target_compile_definitions(inviwo-unittests-basewebgpu PRIVATE IVW_TEST_WEBGPU_PNG)
endif()

if(IVW_CFG_EMBED_SHADERS)
    set(wgsl "#pragma once\nnamespace inviwo::webgpu {\n")
    string(APPEND wgsl "inline std::string_view embeddedSource(std::string_view name) {\n")
    foreach(source IN LISTS WGSL_FILES)
        get_filename_component(name "${source}" NAME)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
        file(READ "${source}" code)
        string(APPEND wgsl "    if (name == \"${name}\") return R\"wgsl(${code})wgsl\";\n")
    endforeach()
    string(APPEND wgsl "    throw Exception(\"Missing embedded WGSL source\");\n}\n}\n")
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/embeddedwgsl.h" CONTENT "${wgsl}")
    target_include_directories(inviwo-module-basewebgpu PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(inviwo-module-basewebgpu PRIVATE IVW_BASEWEBGPU_EMBED)
else()
    ivw_add_to_module_pack("${CMAKE_CURRENT_SOURCE_DIR}/wgsl")
    if(TARGET inviwo-unittests-basewebgpu)
        target_compile_definitions(inviwo-unittests-basewebgpu PRIVATE IVW_TEST_WEBGPU_EXTERNAL)
    endif()
endif()

if(IVW_TEST_INTEGRATION_TESTS AND IVW_MODULE_BASEGL AND IVW_MODULE_GLFW)
    find_package(GTest CONFIG REQUIRED)
    set(test_name inviwo-integrationtests-basewebgpu)
    add_executable(${test_name} tests/integrationtests/basegl-test.cpp)
    target_link_libraries(${test_name} PRIVATE inviwo-module-basewebgpu
        inviwo::module::basegl inviwo::module::glfw GTest::gtest_main)
    set_target_properties(${test_name} PROPERTIES FOLDER integrationtests)
    ivw_define_standard_definitions(${test_name} ${test_name})
    ivw_define_standard_properties(${test_name})
    add_test(NAME ${test_name} COMMAND ${test_name})
endif()
