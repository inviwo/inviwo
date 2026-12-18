ivw_module(WebGPU)

set(HEADER_FILES
    include/inviwo/webgpu/buffer/bufferwebgpu.h
    include/inviwo/webgpu/canvasprocessorwebgpu.h
    include/inviwo/webgpu/geometry/meshwebgpu.h
    include/inviwo/webgpu/image/imagewebgpu.h
    include/inviwo/webgpu/image/layercompute.h
    include/inviwo/webgpu/image/layerwebgpu.h
    include/inviwo/webgpu/rendering/meshdrawerwebgpu.h
    include/inviwo/webgpu/rendering/renderpass.h
    include/inviwo/webgpu/rendering/surface.h
    include/inviwo/webgpu/volume/volumewebgpu.h
    include/inviwo/webgpu/volume/volumecompute.h
    include/inviwo/webgpu/webgpucapabilities.h
    include/inviwo/webgpu/webgpumodule.h
    include/inviwo/webgpu/webgpumoduledefine.h
    include/inviwo/webgpu/webgpuruntime.h
    include/inviwo/webgpu/webgpusettings.h
)
ivw_group("Header Files" ${HEADER_FILES})

set(SOURCE_FILES
    src/allocation.cpp
    src/blit.cpp
    src/converters.cpp
    src/imagewebgpu.cpp
    src/meshdrawerwebgpu.cpp
    src/meshwebgpu.cpp
    src/renderpass.cpp
    src/representations.cpp
    src/surface.cpp
    src/texturecompute.cpp
    src/webgpumodule.cpp
    src/webgpuruntime.cpp
)
ivw_group("Source Files" ${SOURCE_FILES})

ivw_add_unittest(
    tests/unittests/representations-test.cpp
    tests/unittests/webgpu-unittest-main.cpp
    tests/unittests/webgpuruntime-test.cpp
)

ivw_create_module(${SOURCE_FILES} ${HEADER_FILES})
target_sources(inviwo-module-webgpu PRIVATE src/allocation.h src/device.h)
if(EMSCRIPTEN)
    target_compile_options(inviwo-module-webgpu PRIVATE --use-port=emdawnwebgpu)
    target_link_options(inviwo-module-webgpu INTERFACE --use-port=emdawnwebgpu)
else()
    find_package(Dawn CONFIG QUIET)
    if(NOT TARGET dawn::webgpu_dawn)
        message(FATAL_ERROR
            "WebGPU requires Dawn. Add webgpu to VCPKG_MANIFEST_FEATURES or set Dawn_DIR.")
    endif()
    target_link_libraries(inviwo-module-webgpu PRIVATE dawn::webgpu_dawn)
    ivw_vcpkg_install(dawn MODULE WebGPU)
endif()

# Only the integration test needs a window system and a GL context.
if(IVW_TEST_INTEGRATION_TESTS AND IVW_MODULE_GLFW)
    find_package(GTest CONFIG REQUIRED)
    set(test_name inviwo-integrationtests-webgpu)
    add_executable(${test_name} tests/integrationtests/mixed-test.cpp)
    target_link_libraries(${test_name} PRIVATE inviwo-module-webgpu
        inviwo::module::glfw inviwo::module::opengl GTest::gtest_main)
    set_target_properties(${test_name} PROPERTIES FOLDER integrationtests)
    ivw_define_standard_definitions(${test_name} ${test_name})
    ivw_define_standard_properties(${test_name})
    add_test(NAME ${test_name} COMMAND ${test_name})
endif()
