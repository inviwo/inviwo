ivw_module(WebGPU)

find_package(Dawn CONFIG QUIET)
if(NOT TARGET dawn::webgpu_dawn)
    message(FATAL_ERROR
        "WebGPU requires Dawn. Add webgpu to VCPKG_MANIFEST_FEATURES or set Dawn_DIR.")
endif()

set(HEADER_FILES
    include/inviwo/webgpu/webgpucapabilities.h
    include/inviwo/webgpu/webgpumodule.h
    include/inviwo/webgpu/webgpumoduledefine.h
    include/inviwo/webgpu/webgpuruntime.h
    include/inviwo/webgpu/webgpusettings.h
)
ivw_group("Header Files" ${HEADER_FILES})

set(SOURCE_FILES
    src/webgpumodule.cpp
    src/webgpuruntime.cpp
)
ivw_group("Source Files" ${SOURCE_FILES})

ivw_add_unittest(
    tests/unittests/webgpu-unittest-main.cpp
    tests/unittests/webgpuruntime-test.cpp
)

ivw_create_module(${SOURCE_FILES} ${HEADER_FILES})
target_link_libraries(inviwo-module-webgpu PRIVATE dawn::webgpu_dawn)
ivw_vcpkg_install(dawn MODULE WebGPU)
