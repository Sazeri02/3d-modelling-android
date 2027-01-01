cmake_minimum_required(VERSION 3.16)
project(thumbmesh_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(THUMBMESH_SANITIZE "Check host builds for memory errors and undefined behavior" OFF)
if (THUMBMESH_SANITIZE)
    if (ANDROID OR MSVC)
        message(FATAL_ERROR "Use a GCC or Clang host toolchain for THUMBMESH_SANITIZE")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_library(thumbmesh_engine STATIC
    src/mesh.cpp
    src/surface.cpp
    src/primitives.cpp
    src/ops.cpp
    src/weld.cpp
    src/modifiers.cpp
    src/scene.cpp
    src/history.cpp
    src/picking.cpp
    src/io.cpp
)
# Keep the serial core inside the engine archive for host tools and Android alike.
set(MANIFOLD_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/third_party/manifold)
file(GLOB MANIFOLD_CORE CONFIGURE_DEPENDS "${MANIFOLD_ROOT}/src/*.cpp")
add_library(thumbmesh_manifold OBJECT ${MANIFOLD_CORE})
target_compile_definitions(thumbmesh_manifold PRIVATE MANIFOLD_PAR=-1)
target_include_directories(thumbmesh_manifold PRIVATE ${MANIFOLD_ROOT}/include)
set_target_properties(thumbmesh_manifold PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(thumbmesh_manifold PRIVATE -ffp-contract=off)
endif()
target_sources(thumbmesh_engine PRIVATE $<TARGET_OBJECTS:thumbmesh_manifold>)
target_include_directories(thumbmesh_engine SYSTEM PRIVATE ${MANIFOLD_ROOT}/include)
target_compile_definitions(thumbmesh_engine PRIVATE MANIFOLD_PAR=-1)


target_include_directories(thumbmesh_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if (MSVC)
    target_compile_options(thumbmesh_engine PRIVATE /W4 /O2)
else()
    target_compile_options(thumbmesh_engine PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()

option(THUMBMESH_BUILD_TESTS "Build ThumbMesh C++ engine unit tests" OFF)

if (THUMBMESH_BUILD_TESTS)
    enable_testing()
    add_executable(thumbmesh_engine_tests tests/engine_tests.cpp)
    target_link_libraries(thumbmesh_engine_tests PRIVATE thumbmesh_engine)
    add_test(NAME thumbmesh_engine_tests COMMAND thumbmesh_engine_tests)
    foreach(suite topology_sweep surface_regressions document_regressions picking_regressions exchange_regressions)
        add_executable(${suite} tests/${suite}.cpp)
        target_link_libraries(${suite} PRIVATE thumbmesh_engine)
        add_test(NAME ${suite} COMMAND ${suite})
    endforeach()
    target_compile_definitions(exchange_regressions PRIVATE ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(durability tests/durability.cpp)
        target_link_libraries(durability PRIVATE thumbmesh_engine)
        target_link_options(durability PRIVATE -Wl,--wrap=fsync,--wrap=write,--wrap=rename)
        add_test(NAME durability COMMAND durability)
    endif()
endif()
