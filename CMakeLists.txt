cmake_minimum_required(VERSION 3.21)

project(StagesOfDeath VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# CommonLibSSE NG (git submodule in extern/): SE and AE, no VR, no tests
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
# Patched for Skyrim 1.7.99+ (see cmake/CommonLibPatch.cmake)
# Compile files in parallel
add_compile_options(/MP8)
include(cmake/CommonLibPatch.cmake)
apply_commonlib_patch("${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG")
add_subdirectory(extern/CommonLibSSE-NG)

add_library(StagesOfDeath SHARED src/main.cpp)
target_link_libraries(StagesOfDeath PRIVATE CommonLibSSE::CommonLibSSE)
set_target_properties(StagesOfDeath PROPERTIES OUTPUT_NAME RigorMortis)
target_compile_options(StagesOfDeath PRIVATE /utf-8 /W4 /permissive-)
