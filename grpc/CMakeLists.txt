cmake_minimum_required(VERSION 3.16)

find_package(Protobuf REQUIRED)
find_package(gRPC REQUIRED)

add_library(sagedb_grpc STATIC
    grpc_server.cpp
)

target_include_directories(sagedb_grpc PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../engine/include
    ${Protobuf_INCLUDE_DIRS}
)

target_compile_definitions(sagedb_grpc PRIVATE SAGEDB_GRPC_ENABLED)

target_compile_options(sagedb_grpc PRIVATE
    /W4 /WX- /permissive- /Zc:__cplusplus /std:c++17
)

target_link_libraries(sagedb_grpc PUBLIC
    sagedb_engine
    gRPC::grpc++
    gRPC::grpc++_reflection
    protobuf::libprotobuf
)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/sage_db.pb.cc
           ${CMAKE_CURRENT_BINARY_DIR}/sage_db.pb.h
           ${CMAKE_CURRENT_BINARY_DIR}/sage_db.grpc.pb.cc
           ${CMAKE_CURRENT_BINARY_DIR}/sage_db.grpc.pb.h
    COMMAND protobuf::protoc
    ARGS --grpc_out=${CMAKE_CURRENT_BINARY_DIR}
         --cpp_out=${CMAKE_CURRENT_BINARY_DIR}
         --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
         -I ${CMAKE_CURRENT_SOURCE_DIR}
         ${CMAKE_CURRENT_SOURCE_DIR}/sage_db.proto
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/sage_db.proto
    COMMENT "Generating gRPC C++ sources from sage_db.proto"
)

target_sources(sagedb_grpc PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/sage_db.pb.cc
    ${CMAKE_CURRENT_BINARY_DIR}/sage_db.grpc.pb.cc
)

target_include_directories(sagedb_grpc PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
)
