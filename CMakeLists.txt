cmake_minimum_required(VERSION 3.16)
project(stl_mesh_analyzer VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(STL_BUILD_TESTS "Build unit tests" ON)
option(STL_BUILD_VIEWER "Build the OpenGL viewer (stlview)" ON)
option(STL_BUILD_CLASSIFIER "Build the ONNX part classifier (needs ONNX Runtime)" ON)

add_library(stlmesh
  src/mesh.cpp
  src/stl_io.cpp
  src/analysis.cpp
  src/quality.cpp
  src/shapes.cpp
  src/features.cpp
  src/parts.cpp)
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

add_executable(stldataset apps/stldataset.cpp)
target_link_libraries(stldataset PRIVATE stlmesh)

if(STL_BUILD_VIEWER)
  find_package(OpenGL REQUIRED)
  # Use an installed GLFW if there is one, otherwise download it.
  find_package(glfw3 3.3 CONFIG QUIET)
  if(NOT glfw3_FOUND)
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 is enough on Linux
    FetchContent_Declare(glfw
      URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(glfw)
  endif()
  add_executable(stlview apps/stlview.cpp)
  target_link_libraries(stlview PRIVATE stlmesh glfw OpenGL::GL)
endif()

if(STL_BUILD_CLASSIFIER)
  find_package(onnxruntime CONFIG QUIET)
  if(onnxruntime_FOUND)
    add_library(stlml src/classifier.cpp)
    target_link_libraries(stlml PUBLIC stlmesh PRIVATE onnxruntime::onnxruntime)
    target_compile_definitions(stlml PRIVATE
      STL_DEFAULT_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/models/part_classifier.onnx")
    add_executable(stlclassify apps/stlclassify.cpp)
    target_link_libraries(stlclassify PRIVATE stlml)
  else()
    message(STATUS "ONNX Runtime not found: skipping stlclassify (brew install onnxruntime)")
  endif()
endif()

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
    tests/test_quality.cpp
    tests/test_features.cpp)
  target_link_libraries(stlmesh_tests PRIVATE stlmesh GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(stlmesh_tests)

  if(TARGET stlml)
    add_executable(stlml_tests tests/test_classifier.cpp)
    target_link_libraries(stlml_tests PRIVATE stlml GTest::gtest_main)
    # Loading ONNX Runtime can take seconds on a cold start; list tests at test time.
    gtest_discover_tests(stlml_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
  endif()
endif()
