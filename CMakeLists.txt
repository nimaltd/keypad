cmake_minimum_required(VERSION 3.16)

# For a CMake project that does not use libnima. In your CMakeLists.txt:
#
#   add_subdirectory(osal)
#   add_subdirectory(keypad)
#   target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::keypad)
#
# INTERFACE on purpose, the same kind of target libnima writes: keypad.c is
# compiled as part of your own target, so it finds main.h and the HAL with your
# include paths and defines. The host tests are a project of their own, in test/.

add_library(keypad_lib INTERFACE)
add_library(nimaltd::keypad ALIAS keypad_lib)

target_sources(keypad_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/keypad.c)
target_include_directories(keypad_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(keypad_lib INTERFACE c_std_11)

# keypad_read() waits through osal. Add it to the build as well, with
# add_subdirectory(osal), before or after this one.
target_link_libraries(keypad_lib INTERFACE nimaltd::osal)
