#################################################################################
#
# Inviwo - Interactive Visualization Workshop
#
# Copyright (c) 2013-2026 Inviwo Foundation
# All rights reserved.
# 
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met: 
# 
# 1. Redistributions of source code must retain the above copyright notice, this
# list of conditions and the following disclaimer. 
# 2. Redistributions in binary form must reproduce the above copyright notice,
# this list of conditions and the following disclaimer in the documentation
# and/or other materials provided with the distribution. 
# 
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
# ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
# LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
# ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
# SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
# 
#################################################################################

 ### Generate unittests for modules. ###

# Options for unittests
option(IVW_TEST_UNIT_TESTS "Enable unittests" ON)

# Add unittests
function(ivw_add_unittest)
    if(IVW_TEST_UNIT_TESTS)
        set(${CMAKE_PROJECT_NAME}_UNITTEST_FILES "${ARGN}" PARENT_SCOPE)
    endif()
endfunction()

# Inviwo Unittest Application
function(ivw_make_unittest_target name target)
    set(options "NO_PCH")
    set(oneValueArgs )
    set(multiValueArgs )
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})s

    # Check if there are any tests
    if(NOT IVW_TEST_UNIT_TESTS OR NOT ${CMAKE_PROJECT_NAME}_UNITTEST_FILES)
        return()
    endif()

    set(test_name "inviwo-unittests-${name}")
    ivw_debug_message(STATUS "create unittests: ${name}")

    project(${test_name})

    # Add source files
    set(SOURCE_FILES ${${CMAKE_PROJECT_NAME}_UNITTEST_FILES})
    ivw_group("Test Files" ${SOURCE_FILES})

    # Create application
    add_executable(${test_name} ${SOURCE_FILES})

    find_package(inviwo-testutil CONFIG REQUIRED)
    find_package(GTest CONFIG REQUIRED)
    target_link_libraries(${test_name}
        PUBLIC 
            GTest::gtest
            GTest::gmock
            inviwo::testutil
            ${target}
    )
    set_target_properties(${test_name} PROPERTIES FOLDER unittests)

    if(WIN32 AND MSVC)
        target_link_options(${test_name} PRIVATE /DEBUG:FULL)
    endif()

    # Define defintions and properties
    ivw_define_standard_definitions(${test_name} ${test_name})
    ivw_define_standard_properties(${test_name})

    if(NOT ARG_NO_PCH)
        ivw_compile_optimize_on_target(${test_name})
    endif()
    add_test(NAME ${test_name} COMMAND $<TARGET_FILE:${test_name}>)

endfunction()
