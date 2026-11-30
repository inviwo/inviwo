project(HDF5GLBenchmarks)

set(SOURCE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/hdf5read.cpp)
ivw_group("Source Files" ${SOURCE_FILES})

# Create application
add_executable(bm-hdf5read MACOSX_BUNDLE WIN32 ${SOURCE_FILES})
find_package(benchmark CONFIG REQUIRED)
target_link_libraries(bm-hdf5read
    PUBLIC
        benchmark::benchmark
        inviwo::core
        inviwo::module::base
        inviwo::module::json
        inviwo::module::brushingandlinking
        inviwo::module::dataframe
        inviwo::module::hdf5
        inviwo::module::opengl
        inviwo::module::glfw
        inviwo::module::hdf5gl
)
set_target_properties(bm-hdf5read PROPERTIES FOLDER benchmarks)

# Define defintions and properties
ivw_define_standard_properties(bm-hdf5read)
ivw_define_standard_definitions(bm-hdf5read bm-hdf5read)
