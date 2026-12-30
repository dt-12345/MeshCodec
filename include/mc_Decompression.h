#pragma once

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

    Decompressor(void* mem, size_t memSize, u64 type) : mAllocator(mem, memSize, type) {}

    s32 DecompressFrame(const void* data, size_t size);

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

    const StackAllocator* GetAllocator() const {
        return &mAllocator;
    }

private:
    StackAllocator mAllocator;
    CodecBase* mCodec           = nullptr;
    u32 mStreamOffset           = 0;
    u32 mFrameEndOffset         = 0;
    u32 mPreviousFPUState       = 0;
    [[maybe_unused]] u8 _44[0x80 - 0x44];
};

u32 Decompress(const Decompressor::InitArg& arg, const void* data, size_t size);
u32 CreateDecompressor(Decompressor** out, const Decompressor::InitArg& arg, const void* data, size_t size);

} // namespace mc