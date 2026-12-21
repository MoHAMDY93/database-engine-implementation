cmake_minimum_required(VERSION 3.16)
project(DatabaseEngineImplementation LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(database_engine_tests
    tests/test_main.cpp
    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp
    src/storage/disk/disk_manager.cpp
    src/storage/page/field.cpp
    src/storage/page/page.cpp
    src/storage/page/tuple.cpp
)

target_include_directories(database_engine_tests PRIVATE include)
set_property(TARGET database_engine_tests PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

enable_testing()
add_test(NAME database_engine_tests COMMAND database_engine_tests)
set_tests_properties(database_engine_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")