cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-Wno-error=missing-field-initializers>")

project(smart_heart_connected_memory)

