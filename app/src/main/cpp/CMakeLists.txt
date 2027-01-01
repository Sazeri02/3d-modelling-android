cmake_minimum_required(VERSION 3.22.1)
project(thumbmesh_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Reuse the pure C++20 geometry engine directly.
add_subdirectory(
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../engine
    ${CMAKE_CURRENT_BINARY_DIR}/engine
)

add_library(thumbmesh_native SHARED
    renderer.cpp
    native_bridge.cpp
)

target_include_directories(thumbmesh_native PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../engine/include
)

find_library(log-lib log)
find_library(gles3-lib GLESv3)
find_library(egl-lib EGL)

target_link_libraries(thumbmesh_native
    PRIVATE
        thumbmesh_engine
        ${log-lib}
        ${gles3-lib}
        ${egl-lib}
)
