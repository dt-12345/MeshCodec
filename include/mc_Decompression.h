#pragma once

#include "mc_CompressionFormat.h"
#include "mc_StackAllocator.h"
#include "mc_StreamContext.h"

namespace mc {

class CodecBase;

enum Result {
    SizeMismatch = 0x80000002,
    InvalidCodec = 0x80000007,
    Error8 = 0x80000008,
    Error20 = 0x80000020,
};

class Decompressor {
public:
    struct InitArg {
        StreamContext* indexStream;
        StreamContext* vertexStream;
        void* workMemory;
        size_t workMemorySize;
    };

    Decompressor(void* mem, size_t memSize, u64 type)
        : mAllocator(mem, memSize, type) {}

    s32 DecompressFrame(const u8* data, size_t size);

    void SetFPUState(u32 state) {
        mPreviousFPUState = state;
    }

    u32 GetFPUState() const {
        return mPreviousFPUState;
    }

    void SetCodec(CodecBase* codec) {
        mCodec = codec;
    }

    CodecBase* GetCodec() const {
        return mCodec;
    }

    void SetStreamSizes(u32 stream, u32 end) {
        mStreamOffset = stream;
        mFrameEndOffset = end;
    }

    StackAllocator* GetAllocator() {
        return &mAllocator;
    }

private:
    StackAllocator mAllocator;
    CodecBase* mCodec;
    u32 mStreamOffset;
    u32 mFrameEndOffset;
    u32 mPreviousFPUState;
    [[maybe_unused]] u8 _44[0x80 - 0x44];
};

struct CompressionFlags {
    CodecType codec;
    u32 _04;
};

s32 CreateDecompressor(Decompressor**, const CompressionFlags&, const Decompressor::InitArg&, const ResFrameSize*, u64);
s32 CreateDecompressor(Decompressor**, const Decompressor::InitArg&, const ResCompressionHeader*, u64);

u32 ConvertResult(u64);

} // namespace mc