cmake_minimum_required(VERSION 3.16)
project(dux VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

add_library(duxcore STATIC src/scanner.cpp src/render.cpp src/util.cpp)
target_include_directories(duxcore PUBLIC src)
target_link_libraries(duxcore PUBLIC Threads::Threads)
target_compile_definitions(duxcore PUBLIC DUX_VERSION="${PROJECT_VERSION}")

if(MSVC)
  target_compile_options(duxcore PUBLIC /W4 /utf-8)
else()
  target_compile_options(duxcore PUBLIC -Wall -Wextra -Wpedantic)
endif()

add_executable(dux src/main.cpp)
target_link_libraries(dux PRIVATE duxcore)
install(TARGETS dux RUNTIME DESTINATION bin)

option(DUX_BUILD_TESTS "Build tests" ON)
if(DUX_BUILD_TESTS)
  enable_testing()
  add_executable(dux_tests tests/tests.cpp)
  target_link_libraries(dux_tests PRIVATE duxcore)
  add_test(NAME dux_tests COMMAND dux_tests)
endif()
