#pragma once

#include <cstddef>

namespace mc {

size_t GetMeshCodecPackageDecompressedSize(const void* src, size_t srcSize);
bool DecompressMeshCodecPackage(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);
size_t GetChunkDecompressedSize(const void* src, size_t srcSize);
bool DecompressChunk(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);
size_t GetQuadDecompressedSize(const void* src, size_t srcSize);
bool DecompressQuad(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);

} // namespace mc