CMAKE_MINIMUM_REQUIRED(VERSION 3.18)

project(MeshCodec CXX)

option(MESH_CODEC_BUILD_SHARED "Build as shared library" OFF)
option(MESH_CODEC_BUILD_PROGRAMS "Build programs" ON)
option(MESH_CODEC_BUILD_TESTS "Build test programs" OFF)

if(MESH_CODEC_BUILD_SHARED)
    set(MESH_CODEC_LIBRARY_TYPE SHARED)
else()
    set(MESH_CODEC_LIBRARY_TYPE STATIC)
endif()

set(
    MESH_CODEC_HEADERS
        include/mc_Types.h

        # meshoptimizer derived-ish
        include/mc_IndexCodec.h
        include/mc_VertexCodec.h

        # zstandard
        include/mc_Zstd.h

        include/mc_AttributeCodec.h
        include/mc_BitStream.h
        include/mc_Codec.h
        include/mc_CompressionFormat.h
        include/mc_DecompContext.h
        include/mc_Decompression.h
        include/mc_Float.h
        include/mc_IndexBuffer.h
        include/mc_IndexDecompressor.h
        include/mc_IndexRemap.h
        include/mc_MeshOptimizer.h
        include/mc_StackAllocator.h
        include/mc_StreamContext.h
        include/mc_VertexDecompContext.h
        include/mc_VertexDecompressor.h
        include/mc_VertexRemap.h

        include/mc_MeshCodec.h
)

set(
    MESH_CODEC_SOURCES
        src/mc_Decompression.cpp
        src/mc_Codec.cpp
        src/mc_MeshCodec.cpp
        src/mc_IndexBuffer.cpp
        src/mc_IndexCodec.cpp
        src/mc_IndexDecompressor.cpp
        src/mc_VertexDecompContext.cpp
        src/mc_AttributeStreamInfo.cpp
        src/mc_AttributeCodec.cpp
        src/mc_NullCodec.cpp
        src/mc_ZstdCodec.cpp
        src/mc_Float.cpp
        src/mc_MeshOptimizer.cpp
        src/mc_StackAllocator.cpp
        src/mc_VertexDecompressor.cpp
        src/mc_VertexCodec.cpp
        src/mc_IndexRemap.cpp
        src/mc_Unknown.cpp
        src/mc_VertexRemap.cpp
        src/mc_Zstd.cpp

        # not real
        src/mc_Utility.cpp
)

add_library(MeshCodec ${MESH_CODEC_LIBRARY_TYPE} ${MESH_CODEC_SOURCES})

target_compile_features(MeshCodec PUBLIC cxx_std_20)
set_target_properties(
    MeshCodec PROPERTIES
        CXX_STANDARD 20
        EXPORT_COMPILE_COMMANDS TRUE
)

target_sources(
    MeshCodec
    PUBLIC
        FILE_SET HEADERS
            BASE_DIRS
                "${CMAKE_CURRENT_SOURCE_DIR}/include/"
            FILES
                ${MESH_CODEC_HEADERS}
)

if(MSVC)
    target_compile_options(MeshCodec PRIVATE /W4 /wd4244 /wd4127 /Zc:__cplusplus)
    target_include_directories(MeshCodec PUBLIC lib/float16)
else()
    target_compile_options(MeshCodec PRIVATE -Wall -Wextra)
endif()

set(ZSTD_BUILD_PROGRAMS OFF)
set(ZSTD_BUILD_SHARED OFF)
set(ZSTD_BUILD_TESTS OFF)
set(ZSTD_LEGACY_SUPPORT OFF)
add_subdirectory(lib/zstd/build/cmake)

target_include_directories(MeshCodec PRIVATE lib/zstd/lib)
target_include_directories(MeshCodec PRIVATE src/include)
target_include_directories(MeshCodec PUBLIC src/)

target_link_libraries(MeshCodec PRIVATE libzstd_static)

if(MESH_CODEC_BUILD_PROGRAMS)
    add_subdirectory(programs)
endif()

if (MESH_CODEC_BUILD_TESTS)
    add_subdirectory(tests)
endif()