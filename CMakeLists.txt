cmake_minimum_required(VERSION 3.24)
project(PetChirpSettings LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(PCS_DEFS WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
set(PCS_OPTS /W4 /permissive- /utf-8)

# Unit tests: the pure logic (no game).
add_executable(PetChirpTests tests/test_main.cpp tests/test_policy.cpp tests/test_config.cpp tests/test_mem.cpp tests/test_scan.cpp src/policy.cpp src/config.cpp src/mem.cpp src/scan.cpp)
target_include_directories(PetChirpTests PRIVATE src tests)
target_compile_definitions(PetChirpTests PRIVATE ${PCS_DEFS})
target_compile_options(PetChirpTests PRIVATE ${PCS_OPTS})

# Offline harness: the game addresses, found by search alone in the exe on disk.
set(PCS_GAME_SOURCES src/addrs.cpp src/mem.cpp src/names.cpp src/scan.cpp src/resolver.cpp src/log.cpp src/game.cpp)
add_executable(PetChirpResolveTest tools/resolve_test.cpp ${PCS_GAME_SOURCES})
target_include_directories(PetChirpResolveTest PRIVATE src)
target_compile_definitions(PetChirpResolveTest PRIVATE ${PCS_DEFS})
target_compile_options(PetChirpResolveTest PRIVATE ${PCS_OPTS})

# The plugin: PetChirpSettings.asi
add_subdirectory(third_party/minhook)
add_library(PetChirpSettings SHARED src/main.cpp src/voice.cpp src/ini_writer.cpp src/policy.cpp src/config.cpp ${PCS_GAME_SOURCES})
target_include_directories(PetChirpSettings PRIVATE src)
target_compile_definitions(PetChirpSettings PRIVATE ${PCS_DEFS})
target_compile_options(PetChirpSettings PRIVATE ${PCS_OPTS})
set_target_properties(PetChirpSettings PROPERTIES SUFFIX ".asi")
target_link_libraries(PetChirpSettings PRIVATE minhook)
