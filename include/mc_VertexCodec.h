#pragma once

#include "mc_Types.h"
#include "mc_DecompContext.h"

// unlike the index codec, the stuff here seems to not be based on meshoptimizer with the exception of the unzigzag utility function
// they generate a "decoding table" with pairs of values + index sizes in bits
// then they read the three bit streams in parallel while referencing this table to generate the output
// this output is then decoded into the vertex encoding info (vertex groups each with a certain number of vertices, backrefs, and a backref offset)
// the final output is then derived using this encoding info and a new decoding stream

namespace mc {

const inline u32 cVertexGroupEncodingTable[26][2] = {
    // each entry is { bitCount, baseCount }
    // bitCount is the number of bits to read from the stream to find the number of additional vertices in the group
    // baseCount is the base number of vertices in the group
    { 1, 0 }, { 1, 2 }, { 1, 4 }, { 1, 6 }, { 2, 8 }, { 2, 0xc }, { 3, 0x10 }, { 3, 0x18 },
    { 4, 0x20 }, { 5, 0x30 }, { 6, 0x50 }, { 7, 0x90 }, { 8, 0x110 }, { 9, 0x210 }, { 0xa, 0x410 },
    { 0xb, 0x810 }, { 0xc, 0x1010 }, { 0xd, 0x2010 }, { 0xe, 0x4010 }, { 0xf, 0x8010 }, { 0x10, 0x10010 },
    { 0x12, 0x20010 }, { 0x14, 0x60010 }, { 0x18, 0x160010 }, { 0x1c, 0x116010 }, { 0, 0x11160010 },
};

enum class ByteStreamEncoding : u32 {
    Arithmetic,
    Huffman,
    RLE,
};

struct ArithmeticDecodingContext {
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

struct ArithmeticTable {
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
    ArithmeticDecodingContext arithmeticCtx;
    union {
        ArithmeticTable arithmeticTable;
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
void DecodeByteStream(T* dst, u32 totalSize, u32 componentCount, u32 groupSizeFactorLog2, DecodingContext* decodeCtx, DecompContext& decompCtx);

} // namespace mc