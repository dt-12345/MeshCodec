#include "mc_VertexCodec.h"
#include "mc_BitStream.h"

#include <algorithm> // std::min

/**
 * meshoptimizer - version 0.22
 *
 * Copyright (C) 2016-2025, by Arseny Kapoulkine (arseny.kapoulkine@gmail.com)
 * Report bugs and download new versions at https://github.com/zeux/meshoptimizer
 *
 * This library is distributed under the MIT License. See notice at the end of this file.
 */

namespace meshopt {

template <typename T>
inline T unzigzag(T v) {
    return -(v & 1) ^ (v >> 1);
}

} // namespace meshopt

// everything here is scuffed bc I don't actually understand what it's doing

namespace mc {

static u32 ReadEncodedDelta(BitStreamReader& stream, u32 baseMagnitude) {
    /*
        baseMagnitude tells at which power of 2 to start at
        baseMagnitude is multiplied by 0x400 for extra precision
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
    const u32 magnitude = baseMagnitude / 0x400;
    const u64 raw = stream.ReadBackwards();
    const u32 nbits = magnitude + Clz(raw) * 2 + 1;
    const u32 delta = static_cast<u32>(raw >> (0x40 - nbits)) - (1 << magnitude);
    stream.AdvanceStreamValue(raw, nbits);
    return delta;
}

static u32 UpdateMagnitude(u32 magnitude, u32 delta) {
    // estimate the next required delta value
    // 0.75 * magnitude + 0.25 * ceil(log2(delta + 1)) * 256
    return magnitude * 3 / 4 +  std::bit_width(delta) * 0x100;
}

u64 GenDecodingTableShifts_(u16* dst, u32 count, DecompContext& ctx, u32 a4, u32 a5, u64 bitInfo) {
    u32 bitOffset = ctx.bitStream0.GetBitOffset();
    u64 remainder = ctx.bitStream0.GetRemainder();

    s32 unkValue = 0;

    u32 unk = a4 << 10;
    u32 bits = bitInfo & 0xffffffff;
    u32 shift = bitInfo >> 0x20;
    while (count != 0) { // the control flow in this loop feels weird, there's probably a better way to do this?
        --count;
        ctx.bitStream0.SetRemainder(remainder);
        u64 value = ctx.bitStream0.ReadBackwards();
        u32 uVar2 = unk >> 10;
        u32 nbits = uVar2 + Clz(value) * 2 + 1;
        bitOffset = (bitOffset | 0x38) - nbits;
        ctx.bitStream0.SetBitOffset(bitOffset);
        remainder = value << nbits;
        ctx.bitStream0.SetRemainder(remainder);
        u32 raw = (-1 << (uVar2 & 0x1f)) + unkValue + (value >> (0x40 - nbits));
        bits += meshopt::unzigzag(raw);
        shift -= bits;
        *dst++ = static_cast<u16>(bits);

        if (count == 0) break;

        unkValue = 0;
        unk = std::min(0x8000 - 0x400 * Clz(shift), (unk * (0x10 - a5) + (0x8000 - 0x400 * Clz(raw)) * a5) >> 4);

        if (raw >> (uVar2 & 0x1f)) continue;

        value = ctx.bitStream0.ReadBackwards();
        nbits = 0x20 - Clz(count);

        u32 i;
        if (Clz(value) >= nbits) {
            remainder = value << nbits;
            bitOffset = (bitOffset | 0x38) - nbits;
            i = count;
            count = 0;
        } else {
            nbits = Clz(value) << 1 | 1;
            remainder = value << nbits;
            bitOffset = (bitOffset | 0x38) - nbits;
            i = (value >> (0x40 - nbits)) - 1;
            count -= i;
        }

        ctx.bitStream0.SetRemainder(remainder);
        ctx.bitStream0.SetBitOffset(bitOffset);

        for (; i != 0; --i) {
            value = ctx.bitStream0.ReadBackwards();
            nbits = unk >> 10;
            remainder = value << (nbits & 0x3f);
            bitOffset = (bitOffset | 0x38) - nbits;
            ctx.bitStream0.SetRemainder(remainder);
            ctx.bitStream0.SetBitOffset(bitOffset);
            raw = (value >> 1) >> (0x3f - nbits);
            bits += meshopt::unzigzag(raw);
            shift -= bits;
            *dst++ = static_cast<u16>(bits);
            unk = std::min(0x8000 - 0x400 * Clz(shift), (unk * (0x10 - a5) + (0x8000 - 0x400 * Clz(raw)) * a5) >> 4);
        }

        unkValue = 1 << (unk >> 10);
    }

    ctx.bitStream0.SetBitOffset(bitOffset);
    ctx.bitStream0.SetRemainder(remainder);

    return bits | static_cast<u64>(shift) << 0x20;
}

u64 GenDecodingTableValues_(u16* dst, u32 count, DecompContext& ctx, u32 a4, u32 a5, u32 base) {
    u32 bitOffset = ctx.bitStream0.GetBitOffset();
    u64 remainder = ctx.bitStream0.GetRemainder();

    s32 unkValue = 0;
    u32 unk = a4 << 10;

    while (count != 0) {
        --count;
        ctx.bitStream0.SetRemainder(remainder);
        u64 value = ctx.bitStream0.ReadBackwards();
        u32 uVar3 = unk >> 10;
        u32 nbits = uVar3 + Clz(value) * 2 + 1;
        remainder = value << nbits;
        bitOffset = (bitOffset | 0x38) - nbits;
        ctx.bitStream0.SetRemainder(remainder);
        ctx.bitStream0.SetBitOffset(bitOffset);
        u32 raw = (-1 << (uVar3 & 0x1f)) + unkValue + (value >> (0x40 - nbits));
        base += raw;
        *dst = static_cast<u16>(base);
        ++base;
        ++dst;

        if (count == 0) break;

        unkValue = 0;
        unk = (unk * (0x10 - a5) + (0x8000 - Clz(raw) * 0x400) * a5) >> 4;

        if (raw >> (uVar3 & 0x1f)) continue;

        value = ctx.bitStream0.ReadBackwards();
        nbits = 0x20 - Clz(count);

        u32 i;
        if (Clz(value) >= nbits) {
            remainder = value << (nbits & 0x3f);
            bitOffset = (bitOffset | 0x38) - nbits;
            i = count;
            count = 0;
        } else {
            nbits = Clz(value) << 1 | 1;
            remainder = value << (nbits & 0x3f);
            bitOffset = (bitOffset | 0x38) - nbits;
            i = (value >> (0x40 - nbits)) - 1;
            count -= i;
        }

        ctx.bitStream0.SetRemainder(remainder);
        ctx.bitStream0.SetBitOffset(bitOffset);

        for (; i != 0; --i) {
            value = ctx.bitStream0.ReadBackwards();
            nbits = unk >> 10;
            remainder = value << (nbits & 0x3f);
            bitOffset = (bitOffset | 0x38) - nbits;
            ctx.bitStream0.SetRemainder(remainder);
            ctx.bitStream0.SetBitOffset(bitOffset);
            raw = (value >> 1) >> (0x3f - nbits);
            base += raw;
            *dst = base;
            ++base;
            ++dst;
            unk = (unk * (0x10 - a5) + (0x8000 - Clz(raw) * 0x400) * a5) >> 4;
        }

        unkValue = 1 << (unk >> 10 & 0x1f);
    }

    ctx.bitStream0.SetBitOffset(bitOffset);
    ctx.bitStream0.SetRemainder(remainder);

    return base;
}

void GenDecodingTable0(void* dst, s32 count0, s32 maxIndexBitSize, DecompContext& ctx) {
    u16* values = reinterpret_cast<u16*>(dst) + (0x1800 - count0);
    u16* shifts = reinterpret_cast<u16*>(dst) + (0x1000 - count0);

    if (count0 < 0xb) {
        u32 bitOffset = ctx.bitStream0.GetBitOffset();
        u64 remainder = ctx.bitStream0.GetRemainder();
        u32 unk = 0;
        u32 accumulator = 0;
        for (s32 i = 0; i < count0; ++i) {
            u64 value = ctx.bitStream0.ReadBackwards();
            u32 nbits = (unk >> 10) + Clz(value) * 2 + 1;
            remainder = value << (nbits & 0x3f);
            bitOffset = (bitOffset | 0x38) - nbits;
            u32 delta = (-1 << (unk >> 10 & 0x1f)) + (value >> (0x40 - nbits));
            accumulator += delta;
            values[i] = static_cast<u16>(accumulator);
            ++accumulator;
            unk = (unk * 0xc - Clz(delta) * 0x1000 + 0x20000) >> 4; // what is this
            ctx.bitStream0.SetBitOffset(bitOffset);
            ctx.bitStream0.SetRemainder(remainder);
        }
    } else {
        GenDecodingTableValues_(values, count0, ctx, 0, 3, 0);
    }
    const u32 unk = count0 < 0xb ? 0xf : 0xe;
    s32 max = 1 << maxIndexBitSize;
    const s32 someCount = count0 != 0 ? max / count0 : 0;
    if (maxIndexBitSize < 4)
        maxIndexBitSize = 3;
    GenDecodingTableShifts_(shifts, count0 - 1, ctx, maxIndexBitSize - 2, unk, someCount | (static_cast<u64>(max) << 0x20));

    u16* out0 = reinterpret_cast<u16*>(dst);
    u16* out1 = reinterpret_cast<u16*>(dst) + 0x1000;
    if (count0 > 1) {
        for (s32 i = 0; i != count0 - 1; ++i) {
            u16 shift = *shifts++;
            u16 value = *values++;
            u32 index = 0;
            if (shift > 1) {
                for (u32 j = shift >> 1; j != 0; --j) {
                    out0[0] = index++;
                    out0[1] = shift;
                    out0[2] = index++;
                    out0[3] = shift;
                    out1[0] = value;
                    out1[1] = value;
                    out0 += 4;
                    out1 += 2;
                }
            }
            if (shift & 1) {
                out0[0] = index;
                out0[1] = shift;
                out1[0] = value;
                out0 += 2;
                ++out1;
            }
            max -= shift;
        }
    }

    u16 index;
    u16 value = *values;
    if (max < 2) {
        index = 0;
    } else {
        index = 0;
        for (u32 i = max >> 1; i != 0; --i) {
            out0[0] = index++;
            out0[1] = max;
            out0[2] = index++;
            out0[3] = max;
            out1[0] = value;
            out1[1] = value;
            out0 += 4;
            out1 += 2;
        }
    }
    if (max & 1) {
        out0[0] = index;
        out0[1] = max;
        out1[0] = value;
    }
}

/*
    this is a frequency table
    struct Entry {
        u16 value;
        u16 depth; // also represents the number of bits required to encode this index
    };
    the final table here must be 2^N entries where N is maxIndexBitSize
    each unique entry appears 2^(N-depth) times
    the entries are ordered by depth - this ensures that only the top depth bits affect the entry read
    there can be at most 2^depth - 1 values at a given depth
    lower depths correspond to more frequently occurring values as they require less bits to encode

    ex.
        N = 6, 1 value at depth 1 => first 32 entries are that value
        each read when decoding reads a 6 bit index
        0-31 all return the same value => the top bit alone is enough to select the entry
        sorting entries by depth means the bottom bits won't affect anything
        => this means the bottom 5 bits can be anything so we can reuse them for the next index

    N <= 10 (any more and we spill into the work area)
*/
void GenFrequencyTable(FrequencyTableEntry* tbl, DecompContext& ctx, u32 valueCount, u32 maxIndexBitSize) {
    constexpr u32 END_INDEX = 0x800;

    const u32 valueCountScratchStartIndex = END_INDEX - maxIndexBitSize;
    const u32 valueScratchStartIndex = END_INDEX - valueCount;

    {
        // Extract value counts into scratch region
        u32 valueCountScratchIndex = valueCountScratchStartIndex;
        u32 remainingValues = valueCount;
        for (u32 i = 1; i < maxIndexBitSize; ++i) {
            const u32 mask = static_cast<u32>(std::min<s32>((1 << i) - 1, remainingValues - 1));
            const u32 nbits = std::bit_width(mask);
            const auto valueCountAtDepth = ctx.bitStream0.ReadBackwards(nbits);
            // borrow the bitWidth field to use for the value count
            tbl[valueCountScratchIndex++].bitWidth = static_cast<u16>(valueCountAtDepth);
            remainingValues -= valueCountAtDepth;
        }
        tbl[valueCountScratchIndex].bitWidth = remainingValues;
    }

    {
        // Extract values into scratch region
        u32 valueCountScratchIndex = valueCountScratchStartIndex;
        u32 valueScratchIndex = valueScratchStartIndex;
        u32 baseMagnitude = 0;
        u32 valueCountAtDepth = 0;
        u32 currentValue = 0;
        for (u32 i = 0; i < valueCount; ++i) {
            if (valueCountAtDepth == 0) {
                while (valueCountAtDepth == 0) {
                    valueCountAtDepth = tbl[valueCountScratchIndex++].bitWidth;
                }
                currentValue = 0;
            }
            
            const auto delta = ReadEncodedDelta(ctx.bitStream0, baseMagnitude);
            currentValue += delta;
            tbl[valueScratchIndex++].value = static_cast<u16>(currentValue++);

            --valueCountAtDepth;
            baseMagnitude = UpdateMagnitude(baseMagnitude, delta);
        }
    }

    {
        // Build frequency table
        u32 valueCountScratchIndex = valueCountScratchStartIndex;
        u32 valueScratchIndex = valueScratchStartIndex;
        u32 index = 0;
        for (u32 i = 1; i < maxIndexBitSize; ++i) {
            const u32 repCount = 1u << (maxIndexBitSize - i);
            const u32 valueCountAtDepth = tbl[valueCountScratchIndex++].bitWidth;
            for (u32 j = 0; j < valueCountAtDepth; ++j, ++valueScratchIndex) {
                for (u32 k = 0; k < repCount; ++k, ++index) {
                    tbl[index].value = tbl[valueScratchIndex].value;
                    tbl[index].bitWidth = i;
                }
            }
        }
        const u32 remaining = tbl[valueCountScratchIndex].bitWidth;
        for (u32 i = 0; i < remaining; ++i, ++index) {
            tbl[index].value = tbl[valueScratchIndex++].value;
            tbl[index].bitWidth = maxIndexBitSize;
        }
    }
}

static std::pair<bool, u32> ReadVarIntPart(BitStreamReader& stream, u32 nbits) {
    const bool readNext = stream.ReadBackwards(1);
    const u32 value = stream.ReadBackwards(nbits);
    return std::make_pair(readNext, value);
}

void GenDecodingTable(DecodingContext* decodeCtx, DecompContext& decompCtx) {
    // 1 bit -> do second read
    // 4 bits -> count low four bits (+1 for value)
    // 1 bit -> do third read
    // 3 bits -> count next three bits (+1 for value)
    // 1 bit -> do fourth read
    // 2 bits -> count next two bits (+1 for value)
    // 7 bits -> count next seven bits (+1 for value)
    u32 valueCount = 0;
    auto [readNext, value] = ReadVarIntPart(decompCtx.bitStream0, 4);
    if (readNext) {
        valueCount += value + 1;
        auto [readNext, value] = ReadVarIntPart(decompCtx.bitStream0, 3);
        valueCount += (value + 1) << 4;
        if (readNext) {
            auto [readNext, value] = ReadVarIntPart(decompCtx.bitStream0, 2);
            valueCount += (value + 1) << (4 + 3);
            if (readNext) {
                value = decompCtx.bitStream0.ReadBackwards(7);
                valueCount += (value + 1) << (4 + 3 + 2);
            }
        }
    } else if (value == 0) {
        u32 repeatValue = 0;
        while (true) {
            auto [readNext, value] = ReadVarIntPart(decompCtx.bitStream0, 7);
            repeatValue = value | repeatValue << 7;
            if (!readNext) {
                break;
            }
        }
        decodeCtx->repeatEncodingValue = repeatValue;
        decodeCtx->encoding = ByteStreamEncoding::_02;
        return;
    } else {
        valueCount = value + 1;
    }

    decodeCtx->encoding = static_cast<ByteStreamEncoding>(decompCtx.bitStream0.ReadBackwards(1));
    decodeCtx->maxIndexBitSize = decompCtx.bitStream0.ReadBackwards(4);

    if (decodeCtx->encoding == ByteStreamEncoding::_00) {
        GenDecodingTable0(decodeCtx->decodingTable, valueCount, decodeCtx->maxIndexBitSize, decompCtx);
    } else {
        GenFrequencyTable(reinterpret_cast<FrequencyTableEntry*>(decodeCtx->decodingTable), decompCtx, valueCount, decodeCtx->maxIndexBitSize);
    }
}

} // namespace mc