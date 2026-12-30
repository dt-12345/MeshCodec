#pragma once

#include "mc_CompressionFormat.h"

namespace mc {

size_t GetFrameSize(const ResCompressionHeader* header);

struct ResMeshCodecPackageHeader {
    u32 magic; // MCPK
    u8 versionMicro;
    u8 versionMinor;
    u16 versionMajor;
    u32 flags;

    u32 GetDecompressedSize() const {
        return (flags >> 5) << (flags & 0xf);
    }

    static constexpr u32 cMagic = 0x4b50434d;
};

// this decompresses a full .bfres.mc file
bool DecompressMC(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);

// the following is for .chunk files (note that cave page files can be compressed either using ZStd or MeshCodec which is defined in the .crbin file)
// in the base game, all .chunk files are MC-compressed while all .quad files are ZStd-compressed

struct ResChunkHeader {
    u32 chunkHash;
    u32 vertexOutputSize;
    u32 indexOutputSize;
    u32 decompressedSize;
    u32 workMemSize;
};

bool DecompressChunk(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);
std::size_t GetQuadDecompressedSize(const void* src, size_t srcSize);
bool DecompressQuad(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);

} // namespace mc