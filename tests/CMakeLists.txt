option(MESH_CODEC_PRINT_SUCCESSES "Print successful test cases" OFF)

add_executable(MeshCodec.Tests)
target_sources(
    MeshCodec.Tests
    PRIVATE
        test_decompression.cpp
)
target_include_directories(
    MeshCodec.Tests
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/lib/PicoSHA2/include/"
        "${CMAKE_CURRENT_SOURCE_DIR}/lib/thread-pool/include/"
)
target_link_libraries(MeshCodec.Tests PRIVATE MeshCodec)
set_target_properties(
    MeshCodec.Tests PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED TRUE
        POSITION_INDEPENDENT_CODE TRUE
        EXPORT_COMPILE_COMMANDS TRUE
)
if(MESH_CODEC_PRINT_SUCCESSES)
    target_compile_definitions(MeshCodec.Tests PRIVATE PRINT_SUCCESSES)
endif()