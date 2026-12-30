#include "mc_DecompContext.h"
#include "mc_IndexCodec.h"
#include "mc_MeshOptimizer.h"
#include "mc_IndexBuffer.h"

#include <cstring> // std::memset

namespace mc {

bool IndexBuffer::ParseIndexHeader(DecompContext& ctx) {
    u32 count = meshopt::decodeVByte(ctx.currentPos);

    if (count) {
        u8 meshoptIdxHeader = *ctx.currentPos++;
        indexFormat = static_cast<IndexFormat>(meshoptIdxHeader & 0xf);
        encodingType = static_cast<EncodingType>(meshoptIdxHeader >> 4);
        blockCount = meshopt::decodeVByte(ctx.currentPos);
        rawCount = meshopt::decodeVByte(ctx.currentPos);
        baseIndex = meshopt::decodeVByte(ctx.currentPos);
        blocksRemaining = blockCount;
        streamCount = count;
        indicesRemaining = rawCount >> (encodingType == EncodingType::_01);
    }

    return count != 0;
}

static inline DecompressIndexFunc GetDecompFunc(EncodingType t) {
    switch (t) {
        case EncodingType::_00:
        case EncodingType::_01:
            return DecompressIndexStream1;
        case EncodingType::_03:
            return DecompressIndexStream3;
        case EncodingType::_02:
        default:
            return DecompressIndexStream2;
    }
}

void IndexBuffer::Decompress(IndexDecompressor& decompressor, DecompContext& ctx, u32 numVertices, u64* decodeBuf, u32 verticesCopied, u32 copyCount, StackAllocator* allocator) {
    if (decodeBuf)
        std::memset(decodeBuf, 0, copyCount * 8);

    if (streamCount == 0)
        return;

    decompressor.SetContext(&ctx);
    decompressor.SetVertexCount(numVertices);
    if (verticesCopied == 0) {
        decompressor.SetBaseIndex(0);
    }

    u32 offset = indexOffset;
    u32 numBlocks = blocksRemaining;
    u32 streams = streamCount;

    DecompressIndexFunc decompFunc = GetDecompFunc(encodingType);

    u32 remaining = decompFunc(&decompressor, streamContext.stream + offset, indexFormat, indicesRemaining, baseIndex, decodeBuf, verticesCopied, copyCount);
    offset += (indicesRemaining - remaining) << static_cast<u32>(indexFormat);
    while (remaining == 0) {
        if (encodingType == EncodingType::_01) {
            u32 size = (rawCount >> 1) << static_cast<u32>(indexFormat);
            u8* ptr = streamContext.stream + offset - size;
            offset += size;
            PostProcessIndexBuffer(ptr, size << 1, ptr, size, rawCount, indexFormat, numVertices, allocator);
        }

        if (numBlocks == 1) {
            --streams;
            offset = (streamContext.alignment + offset - 1) & -streamContext.alignment;
            if (streams == 0) {
                remaining = 0;
                numBlocks = 0;
                break;
            }
            // read new index header
            u8 meshoptIdxHeader = *ctx.currentPos++;
            indexFormat = static_cast<IndexFormat>(meshoptIdxHeader & 0xf);
            encodingType = static_cast<EncodingType>(meshoptIdxHeader >> 4);
            blockCount = meshopt::decodeVByte(ctx.currentPos);
            numBlocks = blockCount;

            decompFunc = GetDecompFunc(encodingType);
        } else {
            --numBlocks;
        }
        
        rawCount = meshopt::decodeVByte(ctx.currentPos);
        baseIndex = meshopt::decodeVByte(ctx.currentPos);
        
        remaining = decompFunc(&decompressor, streamContext.stream + offset, indexFormat, rawCount, baseIndex, decodeBuf, verticesCopied, copyCount);
        offset += (rawCount - remaining) << static_cast<u32>(indexFormat);
    }

    indicesRemaining = remaining;
    blocksRemaining = numBlocks;
    streamCount = streams;
    indexOffset = offset;
}
    
} // namespace mc