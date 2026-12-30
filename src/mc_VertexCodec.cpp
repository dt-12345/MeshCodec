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

struct EntryInfo {
    u32 avgEntriesPerValue;
    u32 entryCount;
};

u64 GenDecodingTableValueCounts_(u16* dst, u32 count, DecompContext& ctx, u32 initialPower, u32 deltaWeight, EntryInfo entryInfo) {
    u32 base = 0;

    u32 magnitude = PowerToMagnitude(initialPower);
    // the number of entries per value is stored as delta
    // the initial value for this is the average number of entries
    u32 numEntriesForValue = entryInfo.avgEntriesPerValue;
    u32 entryCount = entryInfo.entryCount;
    while (count != 0) { // the control flow in this loop feels weird, there's probably a better way to do this?
        --count;
        const u32 power = MagnitudeToPower(magnitude);
        const u32 delta = base + ReadEncodedDelta(ctx.bitStream0, magnitude);
        numEntriesForValue += meshopt::unzigzag(delta);
        entryCount -= numEntriesForValue;
        *dst++ = static_cast<u16>(numEntriesForValue);

        if (count == 0) break;

        base = 0;
        magnitude = std::min(CalcMagnitudeValue(entryCount), UpdateMagnitude(magnitude, delta, deltaWeight));

        if (delta >> power) continue;

        u32 i = ReadEncoded(ctx.bitStream0, count);
        count -= i;

        for (; i != 0; --i) {
            const u32 nbits = MagnitudeToPower(magnitude);
            const u32 raw = ctx.bitStream0.ReadBackwards(nbits);
            const u32 delta = nbits == 0 ? 0 : raw;
            numEntriesForValue += meshopt::unzigzag(delta);
            entryCount -= numEntriesForValue;
            *dst++ = static_cast<u16>(numEntriesForValue);
            magnitude = std::min(CalcMagnitudeValue(entryCount), UpdateMagnitude(magnitude, delta, deltaWeight));
        }

        base = 1 << MagnitudeToPower(magnitude);
    }

    return numEntriesForValue | static_cast<u64>(entryCount) << 0x20;
}

u64 GenDecodingTableValues_(u16* dst, u32 count, DecompContext& ctx, u32 initialPower, u32 deltaWeight, u32 bits) {
    u32 base = 0;
    u32 magnitude = PowerToMagnitude(initialPower);

    while (count != 0) {
        --count;
        const u32 power = MagnitudeToPower(magnitude);
        const u32 delta = base + ReadEncodedDelta(ctx.bitStream0, magnitude);
        bits += delta;
        *dst++ = static_cast<u16>(bits++);

        if (count == 0) break;

        base = 0;
        magnitude = UpdateMagnitude(magnitude, delta, deltaWeight);

        if (delta >> power) continue;

        u32 i = ReadEncoded(ctx.bitStream0, count);
        count -= i;

        for (; i != 0; --i) {
            const u32 nbits = MagnitudeToPower(magnitude);
            const u32 raw = ctx.bitStream0.ReadBackwards(nbits);
            const u32 delta = nbits == 0 ? 0 : raw;
            bits += delta;
            *dst++ = static_cast<u16>(bits++);
            magnitude = UpdateMagnitude(magnitude, delta, deltaWeight);
        }

        base = 1 << MagnitudeToPower(magnitude);
    }

    return bits;
}

void GenDecodingTable0(DecodingTable* tbl, s32 valueCount, s32 maxIndexBitSize, DecompContext& ctx) {
    u16* values = reinterpret_cast<u16*>(tbl->values + TABLE_SIZE) - valueCount;
    u16* valueCounts = reinterpret_cast<u16*>(tbl->entries + TABLE_SIZE) - valueCount;

    if (valueCount < 0xb) {
        u32 magnitude = 0;
        u32 accumulator = 0;
        for (s32 i = 0; i < valueCount; ++i) {
            const auto delta = ReadEncodedDelta(ctx.bitStream0, magnitude);
            accumulator += delta;
            values[i] = static_cast<u16>(accumulator++);
            magnitude = UpdateMagnitude(magnitude, delta, 4);
        }
    } else {
        GenDecodingTableValues_(values, valueCount, ctx, 0, 3, 0);
    }
    const u32 deltaWeight = valueCount < 0xb ? 0xf : 0xe;
    s32 entryCount = 1 << maxIndexBitSize;
    const s32 avgEntriesPerValue = valueCount != 0 ? entryCount / valueCount : 0;
    GenDecodingTableValueCounts_(
        valueCounts, valueCount - 1, ctx, std::max(maxIndexBitSize, 3) - 2,
        deltaWeight, { static_cast<u32>(avgEntriesPerValue), static_cast<u32>(entryCount) }
    );

    DecodingTable::Entry* entry = tbl->entries;
    u16* outValues = tbl->values;
    for (s32 i = 1; i < valueCount; ++i) {
        const u16 count = *valueCounts++;
        const u16 value = *values++;
        u32 index = 0;
        for (u32 j = 0; j < count; ++j) {
            entry->index = index++;
            entry->count = count;
            *outValues++ = value;
            ++entry;
        }
        entryCount -= count;
    }

    const u16 value = *values;
    for (s32 i = 0; i < entryCount; ++i) {
        entry->index = i;
        entry->count = entryCount;
        *outValues++ = value;
        ++entry;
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
void GenFrequencyTable(FrequencyTable* tbl, DecompContext& ctx, u32 valueCount, u32 maxIndexBitSize) {
    const u32 valueCountScratchStartIndex = TABLE_SIZE - maxIndexBitSize;
    const u32 valueScratchStartIndex = TABLE_SIZE - valueCount;

    {
        // Extract value counts into scratch region
        u32 valueCountScratchIndex = valueCountScratchStartIndex;
        u32 remainingValues = valueCount;
        for (u32 i = 1; i < maxIndexBitSize; ++i) {
            const u32 mask = static_cast<u32>(std::min<s32>((1 << i) - 1, remainingValues - 1));
            const u32 nbits = std::bit_width(mask);
            const auto valueCountAtDepth = ctx.bitStream0.ReadBackwards(nbits);
            // borrow the bitWidth field to use for the value count
            tbl->entries[valueCountScratchIndex++].bitWidth = static_cast<u16>(valueCountAtDepth);
            remainingValues -= valueCountAtDepth;
        }
        tbl->entries[valueCountScratchIndex].bitWidth = remainingValues;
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
                    valueCountAtDepth = tbl->entries[valueCountScratchIndex++].bitWidth;
                }
                currentValue = 0;
            }
            
            const auto delta = ReadEncodedDelta(ctx.bitStream0, baseMagnitude);
            currentValue += delta;
            tbl->entries[valueScratchIndex++].value = static_cast<u16>(currentValue++);

            --valueCountAtDepth;
            baseMagnitude = UpdateMagnitude(baseMagnitude, delta, 4);
        }
    }

    {
        // Build frequency table
        u32 valueCountScratchIndex = valueCountScratchStartIndex;
        u32 valueScratchIndex = valueScratchStartIndex;
        u32 index = 0;
        for (u32 i = 1; i < maxIndexBitSize; ++i) {
            const u32 repCount = 1u << (maxIndexBitSize - i);
            const u32 valueCountAtDepth = tbl->entries[valueCountScratchIndex++].bitWidth;
            for (u32 j = 0; j < valueCountAtDepth; ++j, ++valueScratchIndex) {
                for (u32 k = 0; k < repCount; ++k, ++index) {
                    tbl->entries[index].value = tbl->entries[valueScratchIndex].value;
                    tbl->entries[index].bitWidth = i;
                }
            }
        }
        const u32 remaining = tbl->entries[valueCountScratchIndex].bitWidth;
        for (u32 i = 0; i < remaining; ++i, ++index) {
            tbl->entries[index].value = tbl->entries[valueScratchIndex++].value;
            tbl->entries[index].bitWidth = maxIndexBitSize;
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
        GenDecodingTable0(&decodeCtx->decodingTable, valueCount, decodeCtx->maxIndexBitSize, decompCtx);
    } else {
        GenFrequencyTable(&decodeCtx->frequencyTable, decompCtx, valueCount, decodeCtx->maxIndexBitSize);
    }
}

} // namespace mc