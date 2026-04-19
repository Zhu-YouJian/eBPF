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

add_executable(sagedb_tests
    test_skiplist.cpp
    test_memtable.cpp
    test_wal.cpp
    test_block.cpp
    test_bloom_filter.cpp
    test_sstable.cpp
    test_kv_engine.cpp
    test_block_cache.cpp
    test_compaction.cpp
    test_manifest.cpp
)

target_link_libraries(sagedb_tests PRIVATE sagedb_engine GTest::gtest_main)

target_compile_options(sagedb_tests PRIVATE /W4 /WX- /permissive- /Zc:__cplusplus)

include(GoogleTest)
gtest_discover_tests(sagedb_tests)
