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

size_t GetFrameSize(const ResCompressionHeader* header);

// the following is for .bfres.mc files

struct ResMeshCodecHeader {
    u32 magic; // FMSH
    u32 version;
    u32 workMemSize;
    u32 _0c;
    u32 indexOutputSize;
    u32 vertexOutputSize;
    u8 indexAlign;
    u8 vertexAlign;
    ResCompressionHeader compHeader;

    static constexpr u32 cMagic = 0x48534d46;
};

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

// 0x7100da3958 on 1.2.1
// src is a pointer to header struct above, decompresses just the vertex + index buffers
u32 DecompressFMSH(void* dst, size_t dstSize [[maybe_unused]], const void* src, size_t srcSize, void* workBuffer);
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
    ResCompressionHeader compHeader;
};

bool DecompressChunk(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);
std::size_t GetQuadDecompressedSize(const void* src, size_t srcSize);
bool DecompressQuad(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer = nullptr, size_t workBufferSize = 0);

} // namespace mc