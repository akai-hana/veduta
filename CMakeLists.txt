cmake_minimum_required(VERSION 3.16)
project(veduta VERSION 0.1.0 LANGUAGES C)

option(VEDUTA_BUILD_TESTS "Build Veduta tests" ON)

add_library(veduta STATIC
    src/veduta.c
    src/veduta_glsl.c
)
target_compile_features(veduta PUBLIC c_std_99)
set_target_properties(veduta PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
)
target_include_directories(veduta PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
if(MSVC)
    target_compile_options(veduta PRIVATE /W4)
else()
    target_compile_options(veduta PRIVATE -Wall -Wextra)
endif()
if(NOT MSVC)
    target_link_libraries(veduta PUBLIC m)
endif()

include(GNUInstallDirs)
install(TARGETS veduta ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES include/veduta.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

if(VEDUTA_BUILD_TESTS)
    enable_testing()
    add_executable(test_veduta tests/test_veduta.c)
    target_link_libraries(test_veduta PRIVATE veduta)
    add_test(NAME test_veduta COMMAND test_veduta)
endif()
