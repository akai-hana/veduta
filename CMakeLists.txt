# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.16)
project(veduta VERSION 4.4.0 LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(VEDUTA_IS_TOP_LEVEL ON)
else()
    set(VEDUTA_IS_TOP_LEVEL OFF)
endif()

option(VEDUTA_BUILD_TESTS "Build Veduta tests" ${VEDUTA_IS_TOP_LEVEL})
option(VEDUTA_BUILD_EXAMPLES "Build example programs" ${VEDUTA_IS_TOP_LEVEL})
option(VEDUTA_BUILD_BENCHMARKS "Build benchmark harness" ${VEDUTA_IS_TOP_LEVEL})
option(VEDUTA_BUILD_GL_PARITY_TESTS
    "Build optional OpenGL/GLFW runtime GLSL parity test when available" ON)
option(VEDUTA_ENABLE_GLSL "Embed checked-in GLSL snippets in the library" ON)
option(VEDUTA_BUILD_SHARED "Build a shared library instead of a static library" OFF)
option(VEDUTA_INSTALL_AMALGAMATION
    "Install the single-header amalgamation instead of split headers" OFF)
option(VEDUTA_ENABLE_SANITIZERS "Build tests with AddressSanitizer/UBSan" OFF)
option(VEDUTA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(VEDUTA_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/veduta"
    CACHE STRING "Install directory for the CMake package files")

function(veduta_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(VEDUTA_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wstrict-prototypes -Woverlength-strings)
        if(VEDUTA_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

if(VEDUTA_ENABLE_SANITIZERS)
    if(MSVC)
        message(WARNING "VEDUTA_ENABLE_SANITIZERS is only supported with GCC/Clang")
    else()
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

if(VEDUTA_BUILD_SHARED)
    set(VEDUTA_LIBRARY_TYPE SHARED)
else()
    set(VEDUTA_LIBRARY_TYPE STATIC)
endif()

if(VEDUTA_ENABLE_GLSL)
    set(VEDUTA_GLSL_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/veduta_glsl.c)
else()
    set(VEDUTA_GLSL_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/veduta_glsl_stub.c)
endif()

add_library(veduta ${VEDUTA_LIBRARY_TYPE}
    src/veduta.c
    ${VEDUTA_GLSL_SOURCE}
)
add_library(veduta::veduta ALIAS veduta)
set_target_properties(veduta PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
    POSITION_INDEPENDENT_CODE ON
)
if(VEDUTA_BUILD_SHARED)
    set_target_properties(veduta PROPERTIES
        C_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN YES
    )
    target_compile_definitions(veduta
        PRIVATE VD_EXPORTS
        PUBLIC VD_SHARED)
endif()
veduta_enable_warnings(veduta)
target_include_directories(veduta PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
if(NOT MSVC)
    target_link_libraries(veduta PUBLIC m)
endif()

install(TARGETS veduta
    EXPORT vedutaTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
if(VEDUTA_INSTALL_AMALGAMATION)
    install(FILES single_include/veduta.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
else()
    install(FILES include/veduta.h include/veduta_defs.inc
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
install(FILES man/veduta.3 DESTINATION ${CMAKE_INSTALL_MANDIR}/man3)
install(FILES
    glsl/veduta_defs.glsl
    glsl/veduta_ray.glsl
    glsl/veduta_direct.glsl
    DESTINATION ${CMAKE_INSTALL_DATADIR}/veduta/glsl)

install(EXPORT vedutaTargets
    FILE vedutaTargets.cmake
    NAMESPACE veduta::
    DESTINATION ${VEDUTA_INSTALL_CMAKEDIR}
)
configure_package_config_file(
    cmake/vedutaConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/vedutaConfig.cmake
    INSTALL_DESTINATION ${VEDUTA_INSTALL_CMAKEDIR}
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/vedutaConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/vedutaConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/vedutaConfigVersion.cmake
    DESTINATION ${VEDUTA_INSTALL_CMAKEDIR}
)

if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
    set(VEDUTA_PC_PREFIX_VALUE "${CMAKE_INSTALL_PREFIX}")
    set(VEDUTA_PC_LIBDIR_VALUE "${CMAKE_INSTALL_FULL_LIBDIR}")
else()
    file(RELATIVE_PATH VEDUTA_PC_PREFIX_REL
        "/__veduta_prefix__/${CMAKE_INSTALL_LIBDIR}/pkgconfig"
        "/__veduta_prefix__")
    string(REGEX REPLACE "/$" "" VEDUTA_PC_PREFIX_REL "${VEDUTA_PC_PREFIX_REL}")
    set(VEDUTA_PC_PREFIX_VALUE "\${pcfiledir}/${VEDUTA_PC_PREFIX_REL}")
    set(VEDUTA_PC_LIBDIR_VALUE "\${prefix}/${CMAKE_INSTALL_LIBDIR}")
endif()
if(IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
    set(VEDUTA_PC_INCLUDEDIR_VALUE "${CMAKE_INSTALL_FULL_INCLUDEDIR}")
else()
    set(VEDUTA_PC_INCLUDEDIR_VALUE "\${prefix}/${CMAKE_INSTALL_INCLUDEDIR}")
endif()
if(NOT MSVC)
    set(VEDUTA_PC_PRIVATE_LIBS "-lm")
else()
    set(VEDUTA_PC_PRIVATE_LIBS "")
endif()
if(VEDUTA_BUILD_SHARED)
    set(VEDUTA_PC_DEFINES "-DVD_SHARED")
else()
    set(VEDUTA_PC_DEFINES "")
endif()
configure_file(cmake/veduta.pc.in ${CMAKE_CURRENT_BINARY_DIR}/veduta.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/veduta.pc
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

function(veduta_add_c_test target source)
    add_executable(${target} ${source})
    set_target_properties(${target} PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    veduta_enable_warnings(${target})
    if(MSVC AND VEDUTA_BUILD_SHARED)
        target_compile_definitions(${target} PRIVATE VD_SHARED)
    endif()
endfunction()

function(veduta_add_python_test name script)
    add_test(NAME ${name}
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/${script} ${ARGN})
endfunction()

if(VEDUTA_BUILD_EXAMPLES)
    veduta_add_c_test(veduta_example_cpu_ray examples/cpu_ray.c)
    target_link_libraries(veduta_example_cpu_ray PRIVATE veduta)
    veduta_add_c_test(veduta_example_direct_raster examples/direct_raster.c)
    target_link_libraries(veduta_example_direct_raster PRIVATE veduta)
    if(VEDUTA_ENABLE_GLSL)
        find_package(OpenGL QUIET)
        find_path(GLFW_INCLUDE_DIR NAMES GLFW/glfw3.h)
        find_library(GLFW_LIBRARY NAMES glfw glfw3)
        if(OpenGL_FOUND AND GLFW_INCLUDE_DIR AND GLFW_LIBRARY)
            veduta_add_c_test(veduta_example_fullscreen_warp
                examples/fullscreen_warp.c)
            target_include_directories(veduta_example_fullscreen_warp PRIVATE
                ${GLFW_INCLUDE_DIR})
            target_link_libraries(veduta_example_fullscreen_warp PRIVATE
                veduta OpenGL::GL ${GLFW_LIBRARY})
            if(WIN32)
                target_link_libraries(veduta_example_fullscreen_warp PRIVATE
                    user32 gdi32 shell32)
            endif()
        else()
            message(STATUS
                "GLFW/OpenGL not found; skipping fullscreen warp example")
        endif()
    endif()
endif()

if(VEDUTA_BUILD_BENCHMARKS)
    veduta_add_c_test(veduta_bench bench/bench_veduta.c)
    target_link_libraries(veduta_bench PRIVATE veduta)
endif()

if(VEDUTA_BUILD_TESTS)
    enable_testing()
    veduta_add_c_test(test_veduta tests/test_veduta.c)
    target_link_libraries(test_veduta PRIVATE veduta)
    add_test(NAME test_veduta COMMAND test_veduta)

    veduta_add_c_test(test_property tests/test_property.c)
    target_link_libraries(test_property PRIVATE veduta)
    add_test(NAME test_property COMMAND test_property)

    if(VEDUTA_BUILD_EXAMPLES)
        add_test(NAME veduta_example_cpu_ray
            COMMAND veduta_example_cpu_ray)
        add_test(NAME veduta_example_direct_raster
            COMMAND veduta_example_direct_raster)
    endif()

    if(VEDUTA_ENABLE_GLSL)
        veduta_add_c_test(test_amalgamation_ref tests/amalgamation_smoke.c)
        target_link_libraries(test_amalgamation_ref PRIVATE veduta)
        veduta_add_c_test(test_amalgamation tests/amalgamation_smoke.c)
        target_include_directories(test_amalgamation PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/single_include)
        target_compile_definitions(test_amalgamation PRIVATE VEDUTA_IMPLEMENTATION)
        if(NOT MSVC)
            target_link_libraries(test_amalgamation PRIVATE m)
        endif()
    endif()

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        veduta_add_python_test(veduta_version tests/check_version.py)
        veduta_add_python_test(veduta_defs_sync tools/sync_defs.py --check)
        veduta_add_python_test(veduta_constants tests/check_glsl_constants.py)
        veduta_add_python_test(veduta_docs tests/check_docs.py)
        veduta_add_python_test(veduta_glsl tests/validate_glsl.py)
        veduta_add_python_test(veduta_glsl_embed tools/embed_glsl.py --check)
        veduta_add_python_test(veduta_amalgamation_check
            tests/amalgamation_test.py --check-only)
        veduta_add_python_test(veduta_manpage tests/validate_manpage.py)
        if(VEDUTA_ENABLE_GLSL)
            add_test(NAME veduta_amalgamation
                COMMAND ${Python3_EXECUTABLE}
                        ${CMAKE_CURRENT_SOURCE_DIR}/tests/amalgamation_test.py
                        --library-exe $<TARGET_FILE:test_amalgamation_ref>
                        --amalgamation-exe $<TARGET_FILE:test_amalgamation>)
        endif()
        if(NOT VEDUTA_ENABLE_SANITIZERS)
            add_test(NAME veduta_install_smoke
                COMMAND ${Python3_EXECUTABLE}
                        ${CMAKE_CURRENT_SOURCE_DIR}/tests/install_smoke.py
                        ${CMAKE_BINARY_DIR}
                        --glsl $<IF:$<BOOL:${VEDUTA_ENABLE_GLSL}>,ON,OFF>
                        --shared $<IF:$<BOOL:${VEDUTA_BUILD_SHARED}>,ON,OFF>
                        --amalgamation $<IF:$<BOOL:${VEDUTA_INSTALL_AMALGAMATION}>,ON,OFF>)
        endif()
    else()
        message(STATUS
            "Python 3 interpreter not found; skipping portable script checks")
    endif()

    if(VEDUTA_BUILD_GL_PARITY_TESTS AND VEDUTA_ENABLE_GLSL)
        find_package(OpenGL QUIET)
        find_path(GLFW_INCLUDE_DIR NAMES GLFW/glfw3.h)
        find_library(GLFW_LIBRARY NAMES glfw glfw3)
        if(OpenGL_FOUND AND GLFW_INCLUDE_DIR AND GLFW_LIBRARY)
            veduta_add_c_test(test_glsl_parity tests/test_glsl_parity.c)
            target_include_directories(test_glsl_parity PRIVATE
                ${GLFW_INCLUDE_DIR})
            target_link_libraries(test_glsl_parity PRIVATE
                veduta OpenGL::GL ${GLFW_LIBRARY})
            if(WIN32)
                target_link_libraries(test_glsl_parity PRIVATE
                    user32 gdi32 shell32)
            endif()
            add_test(NAME veduta_glsl_parity COMMAND test_glsl_parity)
            set_tests_properties(veduta_glsl_parity PROPERTIES
                SKIP_RETURN_CODE 77)
        else()
            message(STATUS
                "GLFW/OpenGL not found; skipping runtime GLSL parity test")
        endif()
    endif()
endif()
