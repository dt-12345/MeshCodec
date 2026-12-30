#pragma once

#include "mc_Types.h"
#include "mc_DecompContext.h"

#include <bit>

// unlike the index codec, the stuff here seems to not be based on meshoptimizer with the exception of the unzigzag utility function
// they generate a "decoding table" with pairs of values + index sizes in bits
// then they read the three bit streams in parallel while referencing this table to generate the output
// this output is then decoded into the vertex encoding info (vertex groups each with a certain number of vertices, backrefs, and a backref offset)
// the final output is then derived using this encoding info and a new decoding stream

namespace mc {

inline constexpr u32 MagnitudeToPower(u32 magnitude) {
    return magnitude / 0x400;
}

inline constexpr u32 PowerToMagnitude(u32 power) {
    return power * 0x400;
}

inline u32 CalcEncodingBits(u64 raw, u32 power) {
    return power + Clz(raw) * 2 + 1;
}

inline constexpr u32 UnpackEncoded(u64 raw, u32 nbits, u32 power) {
    return static_cast<u32>(raw >> (0x40 - nbits)) - (1 << power);
}

inline u32 ReadEncodedDelta(BitStreamReader& stream, u32 magnitude) {
    /*
        magnitude tells at which power of 2 to start at
        magnitude is multiplied by 0x400 for extra precision
            0x000-0x3ff     0x400-0x7ff     0x800-0xbff
        1   0b010           N/A             N/A
        2   0b011           0b0100          N/A
        3   0b00100         0b0101          N/A
        4   0b00101         0b0110          0b01000
        5   0b00110         0b0111          0b01001
        6   0b00111         0b001000        0b01010
        7   0b0001000       0b001001        0b01011
        8   0b0001001       0b001010        0b01100
            ...             ...             ...
    */
    const u32 power = MagnitudeToPower(magnitude);
    const u64 raw = stream.ReadBackwards();
    const u32 nbits = CalcEncodingBits(raw, power);
    stream.AdvanceStreamValue(raw, nbits);
    return UnpackEncoded(raw, nbits, power);
}

inline u32 ReadEncoded(BitStreamReader& stream, u32 count) {
    const u64 raw = stream.ReadBackwards();
    const u32 numZeros = Clz(raw);
    const u32 maxZeroBits = std::bit_width(count);
    if (numZeros >= maxZeroBits) {
        stream.AdvanceStreamValue(raw, maxZeroBits);
        return count;
    } else {
        const u32 nbits = CalcEncodingBits(raw, 0);
        stream.AdvanceStreamValue(raw, nbits);
        return UnpackEncoded(raw, nbits, 0);
    }
}

inline constexpr u32 CalcMagnitudeValue(u32 delta) {
    return PowerToMagnitude(std::bit_width(delta));
}

inline constexpr u32 UpdateMagnitude(u32 magnitude, u32 delta, u32 deltaWeight) {
    // deltaWeight should be between 0 and 16
    // ex. deltaWeight = 4 => 0.75 * magnitude + 0.25 * ceil(log2(delta + 1)) * 256
    return magnitude * (0x10 - deltaWeight) / 0x10 +  CalcMagnitudeValue(delta) * deltaWeight / 0x10;
}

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

inline constexpr size_t TABLE_SIZE = 0x800;

struct DecodingTable {
    struct Entry {
        u16 index; // index of this entry among entries with the same value
        u16 count; // how many entries share the same value
    };
    static_assert(sizeof(Entry) == 4);

    Entry entries[TABLE_SIZE];
    u16 values[TABLE_SIZE];
};

struct FrequencyTable {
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
    Encoding1Struct _10;
    union {
        DecodingTable decodingTable; // TODO: better name
        FrequencyTable frequencyTable;
    };
};
static_assert(sizeof(DecodingContext) == 0x3080);

template <typename T>
struct DecodeInfo {
    T* output;
    u32 totalSize;
    u32 count;
    u32 stride;
};

struct BufferView {
    const u8* ptr;
    u32 _08;
    u32 offset;
};

void GenDecodingTable(DecodingContext* decodeCtx, DecompContext& decompCtx);

inline constexpr u32 ExtractLowestSetBit(u32 value) {
    return value & -value;
}

inline constexpr u32 UnsetLowestSetBit(u32 value) {
    return value ^ ExtractLowestSetBit(value);
}

template <typename T>
static void DecodeFunction0(Encoding1Struct& ctx, DecodeInfo<T>& info, BufferView& buffer, const DecodingTable* tbl, u32 indexBitSize) {
    const u8* inStream = buffer.ptr + buffer.offset;
    // ctx._20 is a bitfield representing which indexMask fields are missing
    // ex. if bit 0 of ctx._20 is set, then ctx.indexMasks[0] is skipped
    if (u32 setMask = ctx._20 & 0xf; setMask != 0xf) {
        setMask ^= 0xf; // invert mask to select present indices
        while (setMask != 0) {
            const u8 b = *inStream++;
            const u32 nbytes = b & 0xf;
            u64 value = b >> 4;
            for (u32 i = 0; i < nbytes; ++i) {
                value = value << 8 | *inStream++;
            }
            // index is 0, 1, 2, or 3
            // std::countr_zero(ExtractLowestSetBit(setMask))
            // the inner part is a bit redundant I think
            // the index value is at most 31 bits so +0x80000000 is a flag to indicate that the index is valid
            ctx.indexMasks[Clz(ExtractLowestSetBit(setMask)) ^ 0x1f] = value + 0x80000000;
            setMask = UnsetLowestSetBit(setMask);
            
        }
        ctx._20 |= 0xf; // since we've filled the mask values, skip doing this next time by disabling all four
    }

    const u32 mask = (1 << indexBitSize) - 1;
    const u32 stride = info.stride;
    const u32* inStream32 = reinterpret_cast<const u32*>(inStream);
    for (u32 i = 0; i < info.count; ++i) {
        u64* v = ctx.indexMasks + (i % 4);
        const u32 index = *v & mask; // mask out the current index value
        info.output[i * stride] = static_cast<T>(tbl->values[index]);
        u64 newIndex = (*v >> indexBitSize) * static_cast<u64>(tbl->entries[index].count) + static_cast<u64>(tbl->entries[index].index);
        if (newIndex >> 0x1f == 0) { // flag not set so we read the next index from the input stream instead
            newIndex = (newIndex << 0x20) | static_cast<u64>(*inStream32++);
        }
        *v = newIndex;
    }
    buffer.offset = static_cast<u32>(reinterpret_cast<uintptr_t>(inStream32) - reinterpret_cast<uintptr_t>(buffer.ptr));
}

/*
    decode groups of three separated by stride elements
        x       y       z       x       y       z
        |_______|_______|       |_______|_______|
    spaced by stride elements       next group
*/
template <typename T>
void DecodeTriplet(T* dst, u32 stride, u32 count, DecompContext& ctx, const FrequencyTable* tbl, u32 maxIndexBitSize) {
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
        const auto entry = tbl->entries[index];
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
static void DecodeTable(T* dst, u32 stride, u32 count, DecodingContext* decodeCtx, BufferView& view, DecompContext& decompCtx) {
    switch (decodeCtx->encoding) {
        case ByteStreamEncoding::_00: {
            DecodeInfo<T> info;
            info.totalSize = stride * count;
            info.output = dst;
            info.count = count;
            info.stride = stride;
            DecodeFunction0(decodeCtx->_10, info, view, &decodeCtx->decodingTable, decodeCtx->maxIndexBitSize);
            break;
        }
        case ByteStreamEncoding::_01:
            DecodeTriplet(dst, stride, count, decompCtx, &decodeCtx->frequencyTable, decodeCtx->maxIndexBitSize);
            break;
        case ByteStreamEncoding::_02:
            DecodeRepeat(dst, decodeCtx->repeatEncodingValue, count, stride);
            break;
        default:
            UNREACHABLE_DEFAULT_CASE
    }
}

template <typename T>
static void DecodeByteStream(T* dst, u32 totalSize, u32 componentCount, u32 groupSizeFactorLog2, DecodingContext* decodeCtx, DecompContext& decompCtx) {
    BufferView view;
    view._08 = 0;
    view.offset = 0;
    view.ptr = decompCtx.currentPos;
    
    // decode into an array of elements (each with componentCount components, each component is sizeof(T))
    // these elements are decoded in groups
    // each decoding table can be used to decode a number of groups

    // total number of elements in the stream
    const u32 totalElementCount = componentCount != 0 ? totalSize / sizeof(T) / componentCount : 0;
    const u32 alignAdd = (1 << groupSizeFactorLog2) - 1; // 2 ^ groupSizeFactorLog2 - 1, for alignment
    u32 componentIndex = 0;
    u32 currElementIndex = 0;
    while (componentIndex < componentCount) {
        GenDecodingTable(decodeCtx, decompCtx);
        s32 groupSize = static_cast<s32>(ReadEncodedDelta(decompCtx.bitStream0, 0)) + 1;
        while (groupSize > 0) {
            // groupSize * 2^groupSizeFactorLog2
            const u32 numElementsInGroup = groupSize << groupSizeFactorLog2;
            s32 remaining = (totalElementCount - currElementIndex + alignAdd) >> groupSizeFactorLog2;
            const u32 offset = componentIndex + currElementIndex * componentCount;
            const u32 count = remaining > groupSize ? numElementsInGroup : (totalElementCount - currElementIndex);
            if (groupSize >= remaining) {
                ++componentIndex; // the current group reaches the end of the stream so we should move onto the next component
            }
            currElementIndex = remaining > groupSize ? (currElementIndex + numElementsInGroup) : 0;
            groupSize -= ((count + alignAdd) >> groupSizeFactorLog2);
            DecodeTable<T>(dst + offset, componentCount, count, decodeCtx, view, decompCtx);
        }
    }
    decompCtx.currentPos = view.ptr + view.offset;
}

} // namespace mc