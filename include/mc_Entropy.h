#pragma once

#include "mc_AttributeCodec.h"
#include "mc_DecompContext.h"

#include "zstd.h"

namespace mc {

enum class ByteStreamEncoding : u32 {
    FSE,
    Huffman,
    RLE,
};

struct FSEDecodingContext {
    u64 indexMasks[4];
    u32 skipIndexBitmask;
    u64 _28;
    u64 _30;
    u64 _38;
    u64 _40;
    u64 _48;
    u64 _50;
    u64 _58;
    u64 _60;
    u64 _68;
};

inline constexpr size_t TABLE_SIZE = 0x800;

struct FSETable {
    struct Entry {
        u16 index; // index of this entry among entries with the same value
        u16 count; // how many entries share the same value
    };
    static_assert(sizeof(Entry) == 4);

    Entry entries[TABLE_SIZE];
    u16 values[TABLE_SIZE];
};

struct HuffmanTable {
    struct Entry {
        u16 value;
        u16 bitWidth;
    };
    static_assert(sizeof(Entry) == 4);

    Entry entries[TABLE_SIZE];
};

struct alignas(0x40) DecodingContext {
    ByteStreamEncoding encoding;
    u32 maxIndexBitSize;
    u32 repeatEncodingValue;
    FSEDecodingContext fseCtx;
    union {
        FSETable fseTable;
        HuffmanTable frequencyTable;
    };
};
static_assert(sizeof(DecodingContext) == 0x3080);

struct BufferView {
    const u8* ptr;
    u32 _08;
    u32 offset;
};

void GenDecodingTable(DecodingContext* decodeCtx, DecompContext& decompCtx);

// this is used for decoding metadata used for later decoding stages (as opposed to raw mesh data)
template <typename T>
void DecodeTable(T* dst, u32 stride, u32 count, DecodingContext* decodeCtx, BufferView& view, DecompContext& decompCtx);

template <typename T>
void DecodeInterleaved(T* dst, u32 totalSize, u32 componentCount, u32 groupSizeFactorLog2, DecodingContext* decodeCtx, DecompContext& decompCtx);

template <typename T>
void DecodeBlocks(T* dst, u32 totalSize, DecodingContext* decodeCtx, DecompContext& decompCtx);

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