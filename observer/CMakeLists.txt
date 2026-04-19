cmake_minimum_required(VERSION 3.16)

find_package(PkgConfig QUIET)

if(PkgConfig_FOUND)
    pkg_check_modules(LIBBPF libbpf>=1.0)
endif()

if(LIBBPF_FOUND)
    add_library(sagedb_observer STATIC
        user/io_observer.cpp
    )

    target_include_directories(sagedb_observer PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/user
        ${LIBBPF_INCLUDE_DIRS}
    )

    target_compile_options(sagedb_observer PRIVATE
        -Wall -Wextra -std=c++17
    )

    target_link_libraries(sagedb_observer PUBLIC
        ${LIBBPF_LIBRARIES}
        elf
        z
        Threads::Threads
    )

    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/io_observer.bpf.o
        COMMAND clang -g -O2 -target bpf
                -D__TARGET_ARCH_${CMAKE_SYSTEM_PROCESSOR}
                -I${CMAKE_CURRENT_SOURCE_DIR}/include
                -c ${CMAKE_CURRENT_SOURCE_DIR}/kernel/io_observer.bpf.c
                -o ${CMAKE_CURRENT_BINARY_DIR}/io_observer.bpf.o
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/kernel/io_observer.bpf.c
                ${CMAKE_CURRENT_SOURCE_DIR}/include/common.h
        COMMENT "Compiling eBPF kernel observer"
    )

    add_custom_target(bpf_program ALL DEPENDS
        ${CMAKE_CURRENT_BINARY_DIR}/io_observer.bpf.o
    )
else()
    message(STATUS "libbpf not found, eBPF observer library will not be built")
endif()

if(BUILD_TESTS)
    add_subdirectory(tests)
endif()
