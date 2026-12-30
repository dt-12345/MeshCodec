#pragma once

#include "mc_CompressionFormat.h"

namespace mc {

#pragma pack(push, 1)
struct ResMeshHeader {
    u32 magic;
    u32 version;
    u32 workMemSize;
    u32 _0c;
    u32 indexOutputSize;
    u32 vertexOutputSize;
    u8 indexAlign;
    u8 vertexAlign;

    static constexpr u32 cMagic = 0x48534d46; // FMSH
};
#pragma pack(pop)
static_assert(sizeof(ResMeshHeader) == 0x1a);

u32 DecompressMesh(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer);
    
} // namespace mc