#include "mc_VertexDecompressor.h"
#include "mc_VertexCodec.h"
#include "mc_DecompContext.h"
#include "mc_StackAllocator.h"

#include "mc_Zstd.h"

#include <algorithm>

namespace mc {

void VertexDecompressor::Initialize(u32, ZSTD_DCtx* dctx, StackAllocator* allocator) {
    mDCtx = dctx;
    mZstdOutputBuffer = reinterpret_cast<u8*>(allocator->Alloc(0x80000, 8));
    mZstdOutputBufferOffset = 0;
    mZstdOutputBufferSize = 0x80000;
    mDecodingContext = allocator->Create<DecodingContext>();
    mStackAllocator = allocator;
    mDecodingContext->fseCtx.skipIndexBitmask = 0;
}

void VertexDecompressor::Finalize() {
    mStackAllocator->Free(mDecodingContext);
    mStackAllocator->Free(mZstdOutputBuffer);
}

void* VertexDecompressor::ProcessBlock(u8*& dst, ElementType type, s32 componentCount, s32 elementCount, u32 extraOutSize, DecompContext& ctx) {
    const s32 totalElementCount = elementCount * componentCount;
    const s32 outputByteSize = totalElementCount << static_cast<u32>(type);

    u8* output;
    void* allocation;
    switch (ctx.bitStream0.ReadBackwards(2)) {
        case 0: { // series of decoding tables but each table can be decoded into one or more output streams
            output = reinterpret_cast<u8*>(mStackAllocator->Alloc(AlignUp(extraOutSize + outputByteSize, 0x10), 0x10));
            allocation = output;

            const u32 estimatedGroupCount = std::max((totalElementCount > -1 ? totalElementCount : totalElementCount + 0xf) >> 4, 1);
            // std::bit_width(estimatedGroupCount - 1) = ceil(log2(estimatedGroupCount))
            const s32 sizeFactor = std::max(std::bit_width(estimatedGroupCount - 1), 4);
            const u32 groupSizeFactor = totalElementCount < 0x4000 ? sizeFactor : 10;
            if (type == ElementType::U8) {
                DecodeInterleaved(output, outputByteSize, componentCount, groupSizeFactor, mDecodingContext, ctx);
            } else {
                DecodeInterleaved(reinterpret_cast<u16*>(output), outputByteSize, componentCount, groupSizeFactor, mDecodingContext, ctx);
            }
            break;
        }
        case 1: { // series of decoding tables but each table can only be decoded into a single output stream
            output = reinterpret_cast<u8*>(mStackAllocator->Alloc(AlignUp(extraOutSize + outputByteSize, 0x10), 0x10));
            allocation = output;

            if (type == ElementType::U8) {
                DecodeBlocks(output, totalElementCount, mDecodingContext, ctx);
            } else {
                DecodeBlocks(reinterpret_cast<u16*>(output), totalElementCount, mDecodingContext, ctx);
            }
            break;
        }
        case 2: { // zstd compressed stream
            allocation = nullptr;

            u32 offset = mZstdOutputBufferOffset;
            InsertBlocks(mDCtx, mZstdOutputBuffer + offset, mZstdOutputBufferSize - offset, mZstdOutputBuffer, offset);
            if (offset + outputByteSize > 0x80000) {
                mZstdOutputBufferSize = offset;
                offset = 0;
            }
            DecompressVertexStream(mDCtx, mZstdOutputBuffer + offset, outputByteSize, &ctx, 0x20000);
            mZstdOutputBufferOffset = offset + outputByteSize;
            output = mZstdOutputBuffer + offset;
            break;
        }
        case 3: { // uncompressed and unencoded stream
            allocation = nullptr;

            output = const_cast<u8*>(ctx.currentPos);
            ctx.currentPos += outputByteSize;
            break;
        }
        default:
            UNREACHABLE_DEFAULT_CASE
    }

    dst = output;

    return allocation;
}
    
} // namespace mc