#pragma once

#include "mc_AttributeCodec.h"

#include "zstd.h"

namespace mc {

struct DecodingContext;
class StackAllocator;

class VertexDecompressor {
public:
    VertexDecompressor() = default;

    void Initialize(u32, ZSTD_DCtx*, StackAllocator*);
    void Finalize();

    void* ProcessBlock(u8*& dst, ElementType type, s32 componentCount, s32 elementCount, u32 extraOutSize, DecompContext& ctx);

private:
    ZSTD_DCtx* mDCtx;
    u8* mZstdOutputBuffer;
    u32 mZstdOutputBufferOffset;
    u32 mZstdOutputBufferSize;
    DecodingContext* mDecodingContext;
    StackAllocator* mStackAllocator;
};



} // namespace mc