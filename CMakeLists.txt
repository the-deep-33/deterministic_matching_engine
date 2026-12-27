cmake_minimum_required(VERSION 3.24)
project(DeterministicMatchingEngine LANGUAGES CXX)
enable_testing()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.zip
    URL_HASH SHA256=63b9c77751a5b8f492486005f67533fdc58682b67476fcb91650be5958d5195a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(googletest)

add_executable(
    tests
    tests/price_test.cpp 
    tests/order_test.cpp 
    tests/quantity_test.cpp 
    tests/slot_map_test.cpp
    tests/bitmap_test.cpp
    tests/linked_queue_test.cpp
    tests/price_levels_test.cpp
    tests/full_book_test.cpp
)
add_executable(reference reference/reference_engine.cpp)
add_executable(engine src/driver.cpp)
add_executable(incognito reference/incognito/incognito_engine.cpp)
add_executable(generator tests/generator.cpp)
add_test(
    NAME reference_test
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/run_cases.sh
                 $<TARGET_FILE:reference>
                 ${CMAKE_SOURCE_DIR}/reference/cases
)
add_test(
    NAME engine_test
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/run_cases.sh
                 $<TARGET_FILE:engine>
                 ${CMAKE_SOURCE_DIR}/reference/cases
)
add_test(
    NAME random_test
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/compare_random.sh
                 $<TARGET_FILE:generator>
                 $<TARGET_FILE:engine>
                 20 20000
                 $<TARGET_FILE:reference>
                 $<TARGET_FILE:incognito>
)
add_test(
    NAME duplicates_test
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/duplicates.sh
                 $<TARGET_FILE:generator>
                 $<TARGET_FILE:engine>
                 7 20000
)
target_include_directories(tests PRIVATE include)
target_include_directories(generator PRIVATE include)
target_include_directories(engine PRIVATE include)
target_link_libraries(tests PRIVATE GTest::gtest_main)
target_compile_options(tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
    $<$<CONFIG:Debug>:-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer>)
target_compile_options(reference PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
    $<$<CONFIG:Debug>:-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer>)
target_compile_options(engine PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
    $<$<CONFIG:Debug>:-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer>)
target_compile_options(generator PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
    $<$<CONFIG:Debug>:-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer>)
target_link_options(tests PRIVATE $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
target_link_options(reference PRIVATE $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
target_link_options(engine PRIVATE $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
target_link_options(generator PRIVATE $<$<CONFIG:Debug>:-fsanitize=address,undefined>)

include(GoogleTest)
gtest_discover_tests(tests)