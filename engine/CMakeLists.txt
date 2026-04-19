cmake_minimum_required(VERSION 3.16)
project(sagedb_engine VERSION 1.1.0 LANGUAGES CXX)

find_package(Threads REQUIRED)

add_library(sagedb_engine STATIC
    src/options.cpp
    src/skiplist.cpp
    src/memtable.cpp
    src/wal.cpp
    src/block.cpp
    src/bloom_filter.cpp
    src/sstable_builder.cpp
    src/sstable.cpp
    src/block_cache.cpp
    src/compaction.cpp
    src/manifest.cpp
    src/kv_engine.cpp
)

target_include_directories(sagedb_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(sagedb_engine PUBLIC Threads::Threads)

target_compile_options(sagedb_engine PRIVATE
    /W4 /WX- /permissive- /Zc:__cplusplus
    $<$<CONFIG:Debug>:/Od /Zi>
    $<$<CONFIG:Release>:/O2 /DNDEBUG>
)

if(BUILD_TESTS)
    add_subdirectory(tests)
endif()
