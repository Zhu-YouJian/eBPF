cmake_minimum_required(VERSION 3.16)
project(SageDB-Lite VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

option(BUILD_TESTS "Build unit tests" ON)
option(BUILD_GRPC "Build gRPC service" ON)
option(BUILD_EBPF "Build eBPF observer" OFF)

add_subdirectory(engine)

if(BUILD_EBPF)
    add_subdirectory(observer)
endif()

if(BUILD_GRPC)
    add_subdirectory(grpc)
endif()

if(BUILD_TESTS)
    enable_testing()
endif()
