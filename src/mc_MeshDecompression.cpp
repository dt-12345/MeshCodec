#include "mc_MeshDecompression.h"
#include "mc_Decompression.h"

namespace mc {

u32 DecompressMesh(void* dst, size_t dstSize [[maybe_unused]], const void* src, size_t srcSize, void* workBuffer) {
    const ResMeshHeader* header = reinterpret_cast<const ResMeshHeader*>(src);

    StreamContext indexContext{
        .stream = reinterpret_cast<u8*>(dst),
        .size = header->indexOutputSize,
        .alignment = header->indexAlign,
    };
    StreamContext vertexContext{
        .stream = reinterpret_cast<u8*>((reinterpret_cast<uintptr_t>(dst) + header->vertexAlign + indexContext.size - 1) & -header->vertexAlign),
        .size = header->vertexOutputSize,
        .alignment = header->vertexAlign,
    };
    
    Decompressor::InitArg initArg{
        .indexStream = &indexContext,
        .vertexStream = &vertexContext,
        .workMemory = workBuffer,
        .workMemorySize = header->workMemSize,
    };

    return Decompress(initArg, header + 1, srcSize - sizeof(ResMeshHeader));
}

} // namespace mc