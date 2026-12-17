cmake_minimum_required(VERSION 3.22)
project(walbench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WALBENCH_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" ON)

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

if(WALBENCH_ENABLE_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(GTest REQUIRED)

add_library(walbench_core STATIC
    src/crc32.cpp
    src/wal_format.cpp
    src/kv_engine.cpp
)
target_include_directories(walbench_core PUBLIC ${PROJECT_SOURCE_DIR}/include)

enable_testing()

add_executable(test_kv_basic tests/test_kv_basic.cpp)
target_link_libraries(test_kv_basic PRIVATE walbench_core GTest::gtest_main)
add_test(NAME kv_basic COMMAND test_kv_basic)

add_executable(test_fault_injection tests/test_fault_injection.cpp)
target_link_libraries(test_fault_injection PRIVATE walbench_core GTest::gtest_main)
add_test(NAME fault_injection COMMAND test_fault_injection)
