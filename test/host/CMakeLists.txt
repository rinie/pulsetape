# Host tests for the hardware-free layers (src/pulsetape, src/decode):
#   cmake -S test/host -B <build dir>
#   cmake --build <build dir> --config Debug
#   ctest --test-dir <build dir> -C Debug --output-on-failure
cmake_minimum_required(VERSION 3.15)
project(pulsetape_host_tests CXX)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

add_executable(kaku_test
  kaku_test.cpp
  ${ROOT}/src/decode/kaku.cpp
  ${ROOT}/src/pulsetape/capture_iface.cpp
  ${ROOT}/src/pulsetape/psi.cpp
  ${ROOT}/src/pulsetape/telegram.cpp)
if(MSVC)
  target_compile_options(kaku_test PRIVATE /W4)
else()
  target_compile_options(kaku_test PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME kaku_test COMMAND kaku_test)
