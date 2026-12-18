cmake_minimum_required(VERSION 3.16)
project(dux VERSION 0.2.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(DUX_BUILD_CLI   "Build the command-line tool (dux)" ON)
option(DUX_BUILD_GUI   "Build the desktop app (Dux)" ON)
option(DUX_BUILD_TESTS "Build tests" ON)

find_package(Threads REQUIRED)

# ---------------------------------------------------------------- core library
add_library(duxcore STATIC
  src/core/scanner.cpp
  src/core/render.cpp
  src/core/util.cpp
  src/core/treemap.cpp
  src/core/filetypes.cpp)
target_include_directories(duxcore PUBLIC src/core)
target_link_libraries(duxcore PUBLIC Threads::Threads)
target_compile_definitions(duxcore PUBLIC DUX_VERSION="${PROJECT_VERSION}")
if(MSVC)
  target_compile_options(duxcore PRIVATE /W4 /utf-8)
  target_compile_definitions(duxcore PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(duxcore PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------- CLI
if(DUX_BUILD_CLI)
  add_executable(dux src/cli/main.cpp)
  target_link_libraries(dux PRIVATE duxcore)
  if(WIN32)
    # Windows file names are case-insensitive: "dux.exe" would clash with the app's "Dux.exe".
    set_target_properties(dux PROPERTIES OUTPUT_NAME "dux-cli")
  endif()
  if(MSVC)
    target_compile_options(dux PRIVATE /W4 /utf-8)
  else()
    target_compile_options(dux PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  install(TARGETS dux RUNTIME DESTINATION bin)
endif()

# ---------------------------------------------------------------- GUI
if(DUX_BUILD_GUI)
  include(cmake/Gui.cmake)
endif()

# ---------------------------------------------------------------- tests
if(DUX_BUILD_TESTS)
  enable_testing()
  add_executable(dux_tests tests/tests.cpp)
  target_link_libraries(dux_tests PRIVATE duxcore)
  add_test(NAME dux_tests COMMAND dux_tests)
endif()
