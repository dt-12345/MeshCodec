add_executable(MCDecompressor)
target_sources(MCDecompressor PRIVATE src/main.cpp)
target_link_libraries(MCDecompressor PRIVATE MeshCodec)
set_target_properties(
    MCDecompressor
    PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED TRUE
        POSITION_INDEPENDENT_CODE TRUE
        EXPORT_COMPILE_COMMANDS TRUE
)

if(MINGW)
    target_compile_options(MCDecompressor PRIVATE -static -static-libgcc -static-libstdc++)
endif()