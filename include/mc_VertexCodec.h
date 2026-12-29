#pragma once

#include "mc_Types.h"
#include "mc_DecompContext.h"

#include <type_traits> // std::is_same_v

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
    _00, _01, _02 /* repeat */,
};

struct Encoding1Struct {
    u64 indexMasks[4];
    u32 _20;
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

struct alignas(0x40) DecodingContext {
    ByteStreamEncoding encoding;
    u32 maxIndexBitSize;
    u32 repeatEncodingValue;
    Encoding1Struct _10;
    u16 decodingTable[0x1800];
};
static_assert(sizeof(DecodingContext) == 0x3080);

template <typename T>
struct DecodeInfo {
    T* output;
    s32 totalSize;
    s32 count;
    s32 elementSize;
};

struct BufferView {
    const u8* ptr;
    u32 _08;
    u32 offset;
};

void GenDecodingTable(DecodingContext* decodeCtx, DecompContext& decompCtx);

template <typename T>
static void DecodeFunction0(Encoding1Struct& ctx, DecodeInfo<T>& info, BufferView& buffer, const u16* tbl, u32 bitSize) {
    if constexpr (!std::is_same_v<T, u8> && !std::is_same_v<T, u16>)
        static_assert(false, "Only supports u8 and u16");
    const u8* inStream = buffer.ptr + buffer.offset;
    u32 unk = ctx._20 & 0xf;
    if (unk != 0xf) {
        unk ^= 0xf;
        while (unk != 0) {
            u8 b = *inStream++;
            u32 nbytes = b & 0xf;
            u64 value = b >> 4;
            if (nbytes) {
                if (nbytes > 3) {
                    for (s32 i = (b & 3) - nbytes; i != 0; i += 4) {
                        value = (value << 0x10) | (inStream[0] << 8) | inStream[1];
                        value = (value << 0x10) | (inStream[2] << 8) | inStream[3];
                        inStream += 4;
                    }
                }
                if (b & 3) {
                    for (u32 i = (b & 3); i != 0; --i) {
                        value = (value << 8) | *inStream++;
                    }
                }
            }
            // index is 0, 1, 2, or 3
            ctx.indexMasks[Clz(unk & -unk) ^ 0x1f] = value + 0x80000000;
            unk = (unk & -unk) ^ unk;
            
        }
        ctx._20 |= 0xf;
    }

    u32 mask = ~(-1 << (bitSize & 0x1f));
    const u32* inStream32 = reinterpret_cast<const u32*>(inStream);
    u32 stride = info.elementSize << 2;
    T* outPtr = info.output;
    const u32* src = reinterpret_cast<const u32*>(tbl);
    if (info.count > 3) {
        u64 v0 = ctx.indexMasks[0];
        u64 v1 = ctx.indexMasks[1];
        u64 v2 = ctx.indexMasks[2];
        u64 v3 = ctx.indexMasks[3];
        for (u32 i = info.count >> 2; i != 0; --i) {
            u32 index0 = v0 & mask;
            u32 value0 = src[index0];
            outPtr[0] = static_cast<T>(tbl[0x1000 + index0]);
            v0 = (v0 >> (bitSize & 0x3f)) * static_cast<u64>(value0 >> 0x10) + static_cast<u64>(value0 & 0xffff);

            u32 index1 = v1 & mask;
            u32 value1 = src[index1];
            outPtr[info.elementSize] = static_cast<T>(tbl[0x1000 + index1]);
            v1 = (v1 >> (bitSize & 0x3f)) * static_cast<u64>(value1 >> 0x10) + static_cast<u64>(value1 & 0xffff);

            u32 index2 = v2 & mask;
            u32 value2 = src[index2];
            outPtr[info.elementSize * 2] = static_cast<T>(tbl[0x1000 + index2]);
            v2 = (v2 >> (bitSize & 0x3f)) * static_cast<u64>(value2 >> 0x10) + static_cast<u64>(value2 & 0xffff);

            u32 index3 = v3 & mask;
            u32 value3 = src[index3];
            outPtr[info.elementSize * 3] = static_cast<T>(tbl[0x1000 + index3]);
            v3 = (v3 >> (bitSize & 0x3f)) * static_cast<u64>(value3 >> 0x10) + static_cast<u64>(value3 & 0xffff);

            if (v0 >> 0x1f == 0)
                v0 = *inStream32++ | (v0 << 0x20);
            
            if (v1 >> 0x1f == 0)
                v1 = *inStream32++ | (v1 << 0x20);
            
            if (v2 >> 0x1f == 0)
                v2 = *inStream32++ | (v2 << 0x20);
            
            if (v3 >> 0x1f == 0)
                v3 = *inStream32++ | (v3 << 0x20);
            
            outPtr += stride;
        }
        ctx.indexMasks[0] = v0;
        ctx.indexMasks[1] = v1;
        ctx.indexMasks[2] = v2;
        ctx.indexMasks[3] = v3;
    }
    u64* v = ctx.indexMasks;
    for (u32 i = info.count & 3; i != 0; --i) {
        u32 index = *v & mask;
        u32 value = src[index];
        *outPtr = static_cast<T>(tbl[0x1000 + index]);
        outPtr += info.elementSize;
        u64 v0 = (*v >> (bitSize & 0x3f)) * static_cast<u64>(value >> 0x10) + static_cast<u64>(value & 0xffff);
        if (v0 >> 0x1f == 0)
            v0 = *inStream32++ | (v0 << 0x20);
        *v = v0;
        ++v;
    }
    buffer.offset = static_cast<u32>(reinterpret_cast<uintptr_t>(inStream32) - reinterpret_cast<uintptr_t>(buffer.ptr));
}

struct FrequencyTableEntry {
    u16 value;
    u16 bitWidth;
};
static_assert(sizeof(FrequencyTableEntry) == 4);

/*
    decode groups of three separated by stride elements
        x       y       z       x       y       z
        |_______|_______|       |_______|_______|
    spaced by stride elements       next group
*/
template <typename T>
void DecodeTriplet(T* dst, u32 stride, u32 count, DecompContext& ctx, const FrequencyTableEntry* tbl, u32 maxIndexBitSize) {
    const u32 shift = 64 - maxIndexBitSize; // shift required to get highest maxIndexBitSize bits

    const auto read = [&ctx, shift](u32 i) -> u64 {
        if (i % 3 == 0) {
            return ctx.bitStream0.ReadBackwards() | ctx.bitStream0.GetRemainder();
        } else if (i % 3 == 1) {
            return ctx.bitStream1.ReadForwards() | ctx.bitStream1.GetRemainder();
        } else {
            return ctx.bitStream2.ReadBackwards() | ctx.bitStream2.GetRemainder();
        }
    };

    const auto advance = [&ctx](u32 i, u64 value, u32 nbits) -> void {
        if (i % 3 == 0) {
            ctx.bitStream0.AdvanceStreamValue(value, nbits);
        } else if (i % 3 == 1) {
            ctx.bitStream1.AdvanceStreamValue(value, nbits);
        } else {
            ctx.bitStream2.AdvanceStreamValue(value, nbits);
        }
    };

    for (u32 i = 0; i < count; ++i) {
        const u64 value = read(i);
        const u32 index = static_cast<u32>(value >> shift);
        const auto entry = tbl[index];
        dst[i * stride] = static_cast<T>(entry.value);
        advance(i, value, entry.bitWidth);
    }
}

template <typename T>
void MemSet(T* dst, u32 value, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        dst[i] = static_cast<T>(value);
    }
}

// copies the provided value into the buffer the provided number of times at the given stride (stride is in terms of number of elements, not bytes)
template <typename T>
void DecodeRepeat(T* dst, u32 value, u32 count, u32 stride) {
    if (stride == 1) {
        MemSet(dst, value, count);
    } else {
        for (u32 i = 0; i < count; ++i) {
            dst[i * stride] = static_cast<T>(value);
        }
    }
}

// this is used for decoding metadata used for later decoding stages (as opposed to raw mesh data)
template <typename T>
static void DecodeTable(T* dst, s32 stride, s32 count, DecodingContext* decodeCtx, BufferView& view, DecompContext& decompCtx) {
    if constexpr (!std::is_same_v<T, u8> && !std::is_same_v<T, u16>)
        static_assert(false, "Only supports u8 and u16");
    switch (decodeCtx->encoding) {
        case ByteStreamEncoding::_00: {
            DecodeInfo<T> info;
            info.totalSize = stride * count;
            info.output = dst;
            info.count = count;
            info.elementSize = stride;
            DecodeFunction0(decodeCtx->_10, info, view, decodeCtx->decodingTable, decodeCtx->maxIndexBitSize);
            break;
        }
        case ByteStreamEncoding::_01:
            DecodeTriplet(dst, stride, count, decompCtx, reinterpret_cast<const FrequencyTableEntry*>(decodeCtx->decodingTable), decodeCtx->maxIndexBitSize);
            break;
        case ByteStreamEncoding::_02:
            DecodeRepeat(dst, decodeCtx->repeatEncodingValue, count, stride);
            break;
        default:
            UNREACHABLE_DEFAULT_CASE
    }
}

template <typename T>
static void DecodeByteStream(T* dst, s32 totalSize, s32 tblCount, u32 elementSize, DecodingContext* decodeCtx, DecompContext& decompCtx) {
    if constexpr (!std::is_same_v<T, u8> && !std::is_same_v<T, u16>)
        static_assert(false, "Only supports u8 and u16");
    
    BufferView view;
    view._08 = 0;
    view.offset = 0;
    view.ptr = decompCtx.currentPos;
    
    if (tblCount < 1) {
        decompCtx.currentPos = view.ptr;
    } else {
        u32 bytesPerTable;
        if constexpr (std::is_same_v<T, u8>)
            bytesPerTable = tblCount != 0 ? totalSize / tblCount : 0;
        else
            bytesPerTable = tblCount != 0 ? (totalSize >> 1 & 0x7fffffff) / tblCount : 0;
        u32 alignAdd = ~(-1 << (elementSize & 0x1f)); // 2 ^ elementSize - 1, for alignment
        s32 index = 0;
        u32 size = 0;
        while (index < tblCount) {
            GenDecodingTable(decodeCtx, decompCtx);
            u32 bitOffset = decompCtx.bitStream0.GetBitOffset();
            u64 remainder = decompCtx.bitStream0.GetRemainder();
            u64 value = decompCtx.bitStream0.ReadBackwards() | remainder;
            s32 nbits = Clz(value) << 1 | 1;
            decompCtx.bitStream0.SetBitOffset((bitOffset | 0x38) - nbits);
            decompCtx.bitStream0.SetRemainder(value << nbits);
            s32 remaining = value >> (0x40 - nbits);
            // loop through sub tables
            do {
                s32 tblSize = remaining << (elementSize & 0x1f);
                s32 remainingSubTblSize = (bytesPerTable - size + alignAdd) >> (elementSize & 0x1f);
                u32 offset = index + size * tblCount;
                u32 elementCount = remainingSubTblSize > remaining ? tblSize : (bytesPerTable - size);
                if (remaining >= remainingSubTblSize)
                    ++index;
                size = remainingSubTblSize > remaining ? (size + tblSize) : 0;
                remaining -= ((elementCount + alignAdd) >> (elementSize & 0x1f));
                DecodeTable<T>(dst + offset, tblCount, elementCount, decodeCtx, view, decompCtx);
            } while (remaining > 0);
        }
        decompCtx.currentPos = view.ptr + view.offset;
    }
}

} // namespace mc