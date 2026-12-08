cmake_minimum_required(VERSION 3.16)
project(smart_heart_firmware_core_tests LANGUAGES CXX)

add_executable(message_test
    message_test.cpp
    ../src/message.cpp
)

target_include_directories(message_test PRIVATE ../include)
target_compile_features(message_test PRIVATE cxx_std_11)
target_compile_options(message_test PRIVATE -Wall -Wextra -Werror)

add_executable(lighting_test
    lighting_test.cpp
    ../src/lighting.cpp
)

target_include_directories(lighting_test PRIVATE ../include)
target_compile_features(lighting_test PRIVATE cxx_std_11)
target_compile_options(lighting_test PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME message_validation COMMAND message_test)
add_test(NAME lighting_engine COMMAND lighting_test)
