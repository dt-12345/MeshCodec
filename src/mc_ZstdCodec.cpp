#include "mc_Codec.h"
#include "mc_DecompContext.h"
#include "mc_MeshOptimizer.h"
#include "mc_StackAllocator.h"
#include "mc_Zstd.h"

#include <algorithm>

namespace mc {

ZStdCodec* ZStdCodec::Create(StackAllocator* allocator) {
    return allocator->Create<ZStdCodec>();
}

void ZStdCodec::Initialize(const StreamContext* indexStream, const StreamContext* vertexStream, u32, StackAllocator* allocator) {
    void* wksp = allocator->Alloc(sizeof(ZSTD_DCtx) + 0x4d8, 8);
    InitializeZstdDCtx(&mDCtx, wksp, sizeof(ZSTD_DCtx) + 0x4d8);

    mStackAllocator = allocator;
    mRemainingIndexSize = indexStream->size;
    mRemainingVertexSize = vertexStream->size;
    mIndexOutputBuffer = indexStream->stream;
    mVertexOutputBuffer = vertexStream->stream;
}

// untested because I have no test cases
void ZStdCodec::Decompress(DecompContext& ctx) {
    size_t sizeRead = 0;
    u32 isNotCompressed = ctx.bitStream0.ReadBackwards(1);
    const u8* currentPos = ctx.currentPos;
    while (sizeRead < 0x25800) {
        currentPos += sizeRead;

        size_t outSize;
        void* outputBuffer;
        if (mRemainingIndexSize != 0) {
            u32 size = std::min(mRemainingIndexSize, 0x20000u);
            mRemainingIndexSize -= size;
            outputBuffer = mIndexOutputBuffer;
            mIndexOutputBuffer += size;
            outSize = static_cast<size_t>(size);
        } else if (mRemainingVertexSize != 0) {
            u32 size = std::min(mRemainingVertexSize, 0x20000u);
            mRemainingVertexSize -= size;
            outputBuffer = mVertexOutputBuffer;
            mVertexOutputBuffer += size;
            outSize = static_cast<size_t>(size);
        } else {
            ctx.currentPos = currentPos;
            return;
        }

        size_t inSize;
        if (!isNotCompressed) {
            sizeRead += static_cast<size_t>(meshopt::decodeVByte(currentPos, reinterpret_cast<u32*>(&inSize)));
        } else {
            inSize = outSize;
        }

        sizeRead += inSize;
        DecompressBlock(mDCtx, outputBuffer, outSize, currentPos, inSize, isNotCompressed);
        isNotCompressed = ctx.bitStream0.ReadBackwards(1);        
    }
    ctx.currentPos = currentPos;
}

void ZStdCodec::Finalize() {
    mStackAllocator->Free(mDCtx);
    mStackAllocator = nullptr;
    mVertexOutputBuffer = nullptr;
    mDCtx = nullptr;
    mIndexOutputBuffer = nullptr;
}

} // namespace mc