# Host tests for the hardware-free code (src/pulsetape, src/decode, event log):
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
add_executable(event_log_test
  event_log_test.cpp
  ${ROOT}/src/app/event_log.cpp)

enable_testing()
foreach(name kaku_test event_log_test)
  if(MSVC)
    target_compile_options(${name} PRIVATE /W4)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endforeach()
