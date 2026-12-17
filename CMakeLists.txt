cmake_minimum_required(VERSION 3.16)
project(stl_mesh_analyzer VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(STL_BUILD_TESTS "Build unit tests" ON)

add_library(stlmesh
  src/mesh.cpp
  src/stl_io.cpp
  src/analysis.cpp
  src/quality.cpp
  src/shapes.cpp)
target_include_directories(stlmesh PUBLIC include)
if(MSVC)
  target_compile_options(stlmesh PRIVATE /W4)
else()
  target_compile_options(stlmesh PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(stlcheck apps/stlcheck.cpp)
target_link_libraries(stlcheck PRIVATE stlmesh)

add_executable(stlgen apps/stlgen.cpp)
target_link_libraries(stlgen PRIVATE stlmesh)

if(STL_BUILD_TESTS)
  enable_testing()
  # Use an installed GoogleTest if there is one, otherwise download it.
  find_package(GTest CONFIG QUIET)
  if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  add_executable(stlmesh_tests
    tests/test_io.cpp
    tests/test_analysis.cpp
    tests/test_quality.cpp)
  target_link_libraries(stlmesh_tests PRIVATE stlmesh GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(stlmesh_tests)
endif()
