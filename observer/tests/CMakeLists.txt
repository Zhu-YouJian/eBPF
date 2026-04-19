cmake_minimum_required(VERSION 3.16)

include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(sagedb_observer_tests
    test_metrics.cpp
)

target_include_directories(sagedb_observer_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../user
)

target_compile_options(sagedb_observer_tests PRIVATE /W4 /WX- /permissive- /Zc:__cplusplus)

target_link_libraries(sagedb_observer_tests PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(sagedb_observer_tests)
