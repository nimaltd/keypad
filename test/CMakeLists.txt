# The host tests, a CMake project of their own: python test/run_tests.py builds
# and runs them. The CMakeLists.txt at the top of the repository is the one for
# your application, and has nothing of the tests.
cmake_minimum_required(VERSION 3.16)
project(keypad_tests LANGUAGES C)
enable_testing()

# Unity is vendored in test/unity. It is third party code, so it is built as its
# own target and is deliberately left out of this project's -Werror.
add_library(unity STATIC unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(KEYPAD_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wundef -Wformat -Wformat-security)
endif()

# keypad as the tests build it. The stub main.h stands in for your project's, and the
# osal in fake/ for the real one, which has its own tests. The test file has a keypad,
# its wires and the clock. One build has keypad_config.h as it ships. The others leave it out, by defining its include guard, and take
# another keypad and other times from the stub.
function(keypad_suite name)
    add_executable(test_${name} test_keypad.c ../src/keypad.c)
    target_include_directories(test_${name} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}/stub
        ${CMAKE_CURRENT_SOURCE_DIR}/fake)
    target_compile_features(test_${name} PRIVATE c_std_11)
    target_compile_definitions(test_${name} PRIVATE ${ARGN})
    target_compile_options(test_${name} PRIVATE ${KEYPAD_WARNINGS})
    target_link_libraries(test_${name} PRIVATE unity)
    add_test(NAME ${name} COMMAND test_${name})
endfunction()

keypad_suite(keypad)
keypad_suite(keypad_8x8 KEYPAD_CONFIG_H TEST_SHAPE=88)
keypad_suite(keypad_1x3 KEYPAD_CONFIG_H TEST_SHAPE=13)
keypad_suite(keypad_3x1 KEYPAD_CONFIG_H TEST_SHAPE=31)
