# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.16)
project(veduta_consumer C)

find_package(veduta CONFIG REQUIRED)
add_executable(consumer main.c)
target_link_libraries(consumer PRIVATE veduta::veduta)
