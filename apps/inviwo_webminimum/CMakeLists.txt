if(NOT EMSCRIPTEN OR BUILD_SHARED_LIBS OR IVW_CFG_RUNTIME_MODULE_LOADING OR NOT IVW_CFG_EMBED_SHADERS)
    message(FATAL_ERROR "The web viewer needs a static Emscripten build with embedded shaders. Use the webminimum preset.")
endif()
if(IVW_WEB_NETWORK_EDITOR AND NOT IVW_ENABLE_QT)
    message(FATAL_ERROR "The web network editor requires Qt. Use the webeditor preset.")
endif()

set(IVW_WEB_WORKSPACE "${CMAKE_CURRENT_SOURCE_DIR}/tornado.inv"
    CACHE FILEPATH "Single-canvas workspace to embed in the browser viewer")
if(NOT EXISTS "${IVW_WEB_WORKSPACE}")
    message(FATAL_ERROR "Cannot find IVW_WEB_WORKSPACE '${IVW_WEB_WORKSPACE}'")
endif()

# Prestart workers so Inviwo can create its thread pool during main().
set(workerCount 4)
if(IVW_ENABLE_QT)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg)
    if(NOT QT_FEATURE_thread OR NOT QT_FEATURE_wasm_exceptions)
        message(FATAL_ERROR "Build Qt for WebAssembly with -feature-thread and -feature-wasm-exceptions.")
    endif()
    set(IVW_WEB_PROPERTY "Raycaster.samplingRate" CACHE STRING "Property path to expose in the Qt viewer")
    set(IVW_WEB_TF_PROPERTY "Raycaster.transferFunction" CACHE STRING
        "Transfer function to edit in the Qt viewer (empty to disable)")
    qt_add_executable(inviwo_webminimum webminimum.cpp)
    # Keep SVG icons for Inviwo controls without importing extra image codecs.
    qt_import_plugins(inviwo_webminimum INCLUDE_BY_TYPE imageformats Qt6::QSvgPlugin)
    set_property(TARGET inviwo_webminimum PROPERTY NO_WASM_DEFAULT_FILES TRUE)
    set_property(TARGET inviwo_webminimum PROPERTY QT_WASM_PTHREAD_POOL_SIZE ${workerCount})
    target_compile_definitions(inviwo_webminimum PRIVATE
        IVW_WEB_PROPERTY="${IVW_WEB_PROPERTY}" IVW_WEB_TF_PROPERTY="${IVW_WEB_TF_PROPERTY}")
    target_link_libraries(inviwo_webminimum PRIVATE inviwo::module::qtwidgets)
    if(IVW_WEB_NETWORK_EDITOR)
        target_sources(inviwo_webminimum PRIVATE webeditor.cpp webeditor.h)
        target_compile_definitions(inviwo_webminimum PRIVATE IVW_WEB_NETWORK_EDITOR)
        target_link_libraries(inviwo_webminimum PRIVATE inviwo::qteditor)
    endif()

    # Keep the core TF presets available to the regular Qt menu in the virtual filesystem.
    file(GLOB_RECURSE tfPresets CONFIGURE_DEPENDS "${IVW_ROOT_DIR}/data/transferfunctions/*.itf")
    foreach(preset IN LISTS tfPresets)
        file(RELATIVE_PATH path "${IVW_ROOT_DIR}" "${preset}")
        target_link_options(inviwo_webminimum PRIVATE "SHELL:--embed-file \"${preset}@/${path}\"")
        set_property(TARGET inviwo_webminimum APPEND PROPERTY LINK_DEPENDS "${preset}")
    endforeach()
else()
    add_executable(inviwo_webminimum webminimum.cpp)
    # Qt's executable finalizer already supplies these Emscripten options.
    target_link_options(inviwo_webminimum PRIVATE
        -sPTHREAD_POOL_SIZE=${workerCount}
        -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=4MB -sMODULARIZE=1 -sEXPORTED_RUNTIME_METHODS=FS)
endif()
target_link_libraries(inviwo_webminimum PRIVATE inviwo::module-system inviwo::module::webgpu)
ivw_define_standard_definitions(inviwo_webminimum inviwo_webminimum)
ivw_define_standard_properties(inviwo_webminimum)
ivw_folder(inviwo_webminimum apps)

target_link_options(inviwo_webminimum PRIVATE
    -sENVIRONMENT=web,worker -sEXPORT_ES6=1
    "--embed-file" "${IVW_WEB_WORKSPACE}@/data/workspaces/viewer.inv"
)
set_property(TARGET inviwo_webminimum APPEND PROPERTY LINK_DEPENDS
    "${IVW_WEB_WORKSPACE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/files.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
    "${CMAKE_CURRENT_SOURCE_DIR}/generate-page.cmake")

# Emscripten's JS imports and embedded JavaScript addresses are specific to
# the linked Wasm binary. Generate the page only once both files are ready.
add_custom_command(TARGET inviwo_webminimum POST_BUILD
    COMMAND "${CMAKE_COMMAND}" "-DWEB_DIR=$<TARGET_FILE_DIR:inviwo_webminimum>"
            "-DWEB_EDITOR=${IVW_WEB_NETWORK_EDITOR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/generate-page.cmake"
    BYPRODUCTS "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/index.html"
    VERBATIM)
