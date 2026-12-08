cmake_minimum_required(VERSION 3.20)
project(raytracer LANGUAGES CXX)

option(ENABLE_GPERFTOOLS_PROFILING "Build with Google Perftools CPU profiler support" OFF)
option(ENABLE_COVERAGE "Build with gcov coverage instrumentation" OFF)
option(BUILD_TESTING "Build unit tests when GoogleTest is available" ON)
option(ENABLE_AVX "Enable AVX2 packet tracing" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(raytracer_core
    geometry/aabb.cc
    geometry/kdtree.cc
    geometry/triangle.cc
    geometry/ray_packet.cc
    world/world.cc
    io/obj_loader.cc
    io/bmp_writer.cc
    view/camera.cc
    view/renderer.cc)
target_include_directories(raytracer_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(raytracer_core PRIVATE -Wall -Wextra -Wpedantic)
if(ENABLE_AVX AND CMAKE_SYSTEM_PROCESSOR MATCHES "(x86_64|AMD64|amd64|i.86)")
    target_compile_options(raytracer_core PRIVATE -mavx2 -mfma)
    target_compile_definitions(raytracer_core PUBLIC RAYTRACER_USE_AVX2=1)
elseif(ENABLE_AVX)
    message(STATUS "AVX2 unavailable on ${CMAKE_SYSTEM_PROCESSOR}; using portable packet fallback")
endif()

add_executable(raytracer raytracer.cc)
target_link_libraries(raytracer PRIVATE raytracer_core)

if(ENABLE_GPERFTOOLS_PROFILING)
    find_library(GPERFTOOLS_PROFILER_LIBRARY profiler REQUIRED)
    target_compile_options(raytracer_core PUBLIC -g -fno-omit-frame-pointer)
    target_link_libraries(raytracer PRIVATE ${GPERFTOOLS_PROFILER_LIBRARY})
endif()
if(ENABLE_COVERAGE)
    target_compile_options(raytracer_core PUBLIC --coverage)
    target_link_options(raytracer_core PUBLIC --coverage)
endif()

if(BUILD_TESTING)
    include(CTest)
    find_package(GTest QUIET)
    if(GTest_FOUND)
        add_subdirectory(tests)
    else()
        message(STATUS "GoogleTest not found; configure with -DBUILD_TESTING=OFF or install GTest")
    endif()
endif()
