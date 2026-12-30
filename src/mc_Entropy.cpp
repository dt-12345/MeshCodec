#include "mc_Entropy.h"
#include "mc_StackAllocator.h"

#include "mc_Zstd.h"

#include <algorithm>
#include <bit>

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
static T unzigzag(T v) {
    return -(v & 1) ^ (v >> 1);
}

} // namespace meshopt

namespace mc {

void VertexDecompressor::Initialize(u32, ZSTD_DCtx* dctx, StackAllocator* allocator) {
    mDCtx = dctx;
    mZstdOutputBuffer = reinterpret_cast<u8*>(allocator->Alloc(0x80000, 8));
    mZstdOutputBufferOffset = 0;
    mZstdOutputBufferSize = 0x80000;
    mDecodingContext = allocator->Create<DecodingContext>();
    mStackAllocator = allocator;
    mDecodingContext->fseCtx.skipIndexBitmask = 0;
}

void VertexDecompressor::Finalize() {
    mStackAllocator->Free(mDecodingContext);
    mStackAllocator->Free(mZstdOutputBuffer);
}

void* VertexDecompressor::ProcessBlock(u8*& dst, ElementType type, s32 componentCount, s32 elementCount, u32 extraOutSize, DecompContext& ctx) {
    const s32 totalElementCount = elementCount * componentCount;
    const s32 outputByteSize = totalElementCount << static_cast<u32>(type);

    u8* output;
    void* allocation;
    switch (ctx.bitStream0.ReadBackwards(2)) {
        case 0: { // series of decoding tables but each table can be decoded into one or more output streams
            output = reinterpret_cast<u8*>(mStackAllocator->Alloc(AlignUp(extraOutSize + outputByteSize, 0x10), 0x10));
            allocation = output;

            const u32 estimatedGroupCount = std::max((totalElementCount > -1 ? totalElementCount : totalElementCount + 0xf) >> 4, 1);
            // std::bit_width(estimatedGroupCount - 1) = ceil(log2(estimatedGroupCount))
            const s32 sizeFactor = std::max(std::bit_width(estimatedGroupCount - 1), 4);
            const u32 groupSizeFactor = totalElementCount < 0x4000 ? sizeFactor : 10;
            if (type == ElementType::U8) {
                DecodeInterleaved(output, outputByteSize, componentCount, groupSizeFactor, mDecodingContext, ctx);
            } else {
                DecodeInterleaved(reinterpret_cast<u16*>(output), outputByteSize, componentCount, groupSizeFactor, mDecodingContext, ctx);
            }
            break;
        }
        case 1: { // series of decoding tables but each table can only be decoded into a single output stream
            output = reinterpret_cast<u8*>(mStackAllocator->Alloc(AlignUp(extraOutSize + outputByteSize, 0x10), 0x10));
            allocation = output;

            if (type == ElementType::U8) {
                DecodeBlocks(output, totalElementCount, mDecodingContext, ctx);
            } else {
                DecodeBlocks(reinterpret_cast<u16*>(output), totalElementCount, mDecodingContext, ctx);
            }
            break;
        }
        case 2: { // zstd compressed stream
            allocation = nullptr;

            u32 offset = mZstdOutputBufferOffset;
            InsertBlocks(mDCtx, mZstdOutputBuffer + offset, mZstdOutputBufferSize - offset, mZstdOutputBuffer, offset);
            if (offset + outputByteSize > 0x80000) {
                mZstdOutputBufferSize = offset;
                offset = 0;
            }
            DecompressVertexStream(mDCtx, mZstdOutputBuffer + offset, outputByteSize, &ctx, 0x20000);
            mZstdOutputBufferOffset = offset + outputByteSize;
            output = mZstdOutputBuffer + offset;
            break;
        }
        case 3: { // uncompressed and unencoded stream
            allocation = nullptr;

            output = const_cast<u8*>(ctx.currentPos);
            ctx.currentPos += outputByteSize;
            break;
        }
        default:
            UNREACHABLE_DEFAULT_CASE
    }

    dst = output;

    return allocation;
}

static constexpr u32 MagnitudeToPower(u32 magnitude) {
    return magnitude / 0x400;
}

static constexpr u32 PowerToMagnitude(u32 power) {
    return power * 0x400;
}

static u32 CalcEncodingBits(u64 raw, u32 power) {
    return power + Clz(raw) * 2 + 1;
}

static constexpr u32 UnpackEncoded(u64 raw, u32 nbits, u32 power) {
    return static_cast<u32>(raw >> (0x40 - nbits)) - (1 << power);
}

static u32 ReadEncodedDelta(BitStreamReader& stream, u32 magnitude) {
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

static u32 ReadEncoded(BitStreamReader& stream, u32 count) {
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

static constexpr u32 CalcMagnitudeValue(u32 delta) {
    return PowerToMagnitude(std::bit_width(delta));
}

static constexpr u32 UpdateMagnitude(u32 magnitude, u32 delta, u32 deltaWeight) {
    // deltaWeight should be between 0 and 16
    // ex. deltaWeight = 4 => 0.75 * magnitude + 0.25 * ceil(log2(delta + 1)) * 256
    return magnitude * (0x10 - deltaWeight) / 0x10 +  CalcMagnitudeValue(delta) * deltaWeight / 0x10;
}

static constexpr u32 ExtractLowestSetBit(u32 value) {
    return value & -value;
}

static constexpr u32 UnsetLowestSetBit(u32 value) {
    return value ^ ExtractLowestSetBit(value);
}

struct ValueContext {
    u32 value;

    u32 Update(u32 value_) {
        value += value_;
        return value++;
    }

    u32 CalcNextMagnitude(u32 magnitude, u32 value, u32 weight) {
        return UpdateMagnitude(magnitude, value, weight);
    }
};

struct ValueCountContext {
    u32 entryCountPerValue;
    u32 entryCount;

    u32 Update(u32 value) {
        entryCountPerValue += meshopt::unzigzag(value);
        entryCount -= entryCountPerValue;
        return entryCountPerValue;
    }

    u32 CalcNextMagnitude(u32 magnitude, u32 value, u32 weight) {
        return std::min(CalcMagnitudeValue(entryCount), UpdateMagnitude(magnitude, value, weight));
    }
};

template <typename Context>
static Context DecodeTableValuesWithContext(u16* dst, u32 count, DecompContext& decompCtx, u32 initialPower, u32 deltaWeight, Context ctx) {
    u32 base = 0;

    u32 magnitude = PowerToMagnitude(initialPower);
    while (count-- > 0) { // the control flow in this loop feels weird, there's probably a better way to do this?
        const u32 power = MagnitudeToPower(magnitude);
        const u32 delta = base + ReadEncodedDelta(decompCtx.bitStream0, magnitude);
        *dst++ = static_cast<u16>(ctx.Update(delta));

        // no more values to decode, we're done
        if (count == 0) {
            break;
        }

        base = 0;
        magnitude = ctx.CalcNextMagnitude(magnitude, delta, deltaWeight);

        if (delta >= 1u << power) {
            continue;
        }

        u32 i = ReadEncoded(decompCtx.bitStream0, count);
        count -= i;

        for (; i > 0; --i) {
            // read deltas from stream without using the base value
            const u32 nbits = MagnitudeToPower(magnitude);
            const u32 raw = decompCtx.bitStream0.ReadBackwards(nbits);
            const u32 delta = nbits == 0 ? 0 : raw;
            *dst++ = static_cast<u16>(ctx.Update(delta));
            magnitude = ctx.CalcNextMagnitude(magnitude, delta, deltaWeight);
        }

        base = 1 << MagnitudeToPower(magnitude);
    }

    return ctx;
}

static void GenFSETable(FSETable* tbl, s32 valueCount, s32 maxIndexBitSize, DecompContext& ctx) {
    u16* values = reinterpret_cast<u16*>(tbl->values + TABLE_SIZE) - valueCount;
    u16* valueCounts = reinterpret_cast<u16*>(tbl->entries + TABLE_SIZE) - valueCount;

    // Extract values into scratch region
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
        DecodeTableValuesWithContext(values, valueCount, ctx, 0, 3, ValueContext{ 0 });
    }

    // Extract value counts into scratch region
    s32 entryCount = 1 << maxIndexBitSize;
    const u32 deltaWeight = valueCount < 0xb ? 0xf : 0xe;
    const s32 avgEntriesPerValue = valueCount != 0 ? entryCount / valueCount : 0;
    DecodeTableValuesWithContext(
        valueCounts, valueCount - 1, ctx, std::max(maxIndexBitSize, 3) - 2,
        deltaWeight, ValueCountContext{ static_cast<u32>(avgEntriesPerValue), static_cast<u32>(entryCount) }
    );

    // Build table
    FSETable::Entry* entry = tbl->entries;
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
static void GenHuffmanTable(HuffmanTable* tbl, DecompContext& ctx, u32 valueCount, u32 maxIndexBitSize) {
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
        decodeCtx->encoding = ByteStreamEncoding::RLE;
        return;
    } else {
        valueCount = value + 1;
    }

    decodeCtx->encoding = static_cast<ByteStreamEncoding>(decompCtx.bitStream0.ReadBackwards(1));
    decodeCtx->maxIndexBitSize = decompCtx.bitStream0.ReadBackwards(4);

    if (decodeCtx->encoding == ByteStreamEncoding::FSE) {
        GenFSETable(&decodeCtx->fseTable, valueCount, decodeCtx->maxIndexBitSize, decompCtx);
    } else {
        GenHuffmanTable(&decodeCtx->frequencyTable, decompCtx, valueCount, decodeCtx->maxIndexBitSize);
    }
}

template <typename T>
struct DecodeInfo {
    T* output;
    u32 totalSize;
    u32 count;
    u32 stride;
};

/*
    decode groups of four separated by stride elements
    x       y       z       w      x       y       z       w
    |_______|_______|_______|      |_______|_______|_______|
    spaced by stride elements              next group
*/
template <typename T>
static void DecodeFSE(FSEDecodingContext& ctx, DecodeInfo<T>& info, BufferView& buffer, const FSETable* tbl, u32 indexBitSize) {
    const u8* inStream = buffer.ptr + buffer.offset;
    // ctx._20 is a bitfield representing which indexMask fields are missing
    // ex. if bit 0 of ctx._20 is set, then ctx.indexMasks[0] is skipped
    if (u32 setMask = ctx.skipIndexBitmask & 0xf; setMask != 0xf) {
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
        ctx.skipIndexBitmask |= 0xf; // since we've filled the mask values, skip doing this next time by disabling all four
    }

    const u32 mask = (1 << indexBitSize) - 1;
    const u32 stride = info.stride;
    const u32* inStream32 = reinterpret_cast<const u32*>(inStream);
    for (u32 i = 0; i < info.count; ++i) {
        u64* v = ctx.indexMasks + (i % 4);
        const u32 index = *v & mask; // mask out the current index value
        info.output[i * stride] = static_cast<T>(tbl->values[index]);
        // adjust for our new interval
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
static void DecodeHuffman(T* dst, u32 stride, u32 count, DecompContext& ctx, const HuffmanTable* tbl, u32 maxIndexBitSize) {
    const u32 shift = 64 - maxIndexBitSize; // shift required to get highest maxIndexBitSize bits

    const auto read = [&ctx](u32 i) -> u64 {
        if (i % 3 == 0) {
            return ctx.bitStream0.ReadBackwards();
        } else if (i % 3 == 1) {
            return ctx.bitStream1.ReadForwards();
        } else {
            return ctx.bitStream2.ReadBackwards();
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
static void MemSet(T* dst, u32 value, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        dst[i] = static_cast<T>(value);
    }
}

// copies the provided value into the buffer the provided number of times at the given stride (stride is in terms of number of elements, not bytes)
template <typename T>
static void DecodeRLE(T* dst, u32 value, u32 count, u32 stride) {
    if (stride == 1) {
        MemSet(dst, value, count);
    } else {
        for (u32 i = 0; i < count; ++i) {
            dst[i * stride] = static_cast<T>(value);
        }
    }
}

template <typename T>
void DecodeTable(T* dst, u32 stride, u32 count, DecodingContext* decodeCtx, BufferView& view, DecompContext& decompCtx) {
    switch (decodeCtx->encoding) {
        case ByteStreamEncoding::FSE: {
            DecodeInfo<T> info;
            info.totalSize = stride * count;
            info.output = dst;
            info.count = count;
            info.stride = stride;
            DecodeFSE(decodeCtx->fseCtx, info, view, &decodeCtx->fseTable, decodeCtx->maxIndexBitSize);
            break;
        }
        case ByteStreamEncoding::Huffman:
            DecodeHuffman(dst, stride, count, decompCtx, &decodeCtx->frequencyTable, decodeCtx->maxIndexBitSize);
            break;
        case ByteStreamEncoding::RLE:
            DecodeRLE(dst, decodeCtx->repeatEncodingValue, count, stride);
            break;
        default:
            UNREACHABLE_DEFAULT_CASE
    }
}

template <typename T>
void DecodeInterleaved(T* dst, u32 totalSize, u32 componentCount, u32 groupSizeFactorLog2, DecodingContext* decodeCtx, DecompContext& decompCtx) {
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

template void DecodeInterleaved<u8>(u8* dst, u32 totalSize, u32 componentCount, u32 groupSizeFactorLog2, DecodingContext* decodeCtx, DecompContext& decompCtx);
template void DecodeInterleaved<u16>(u16* dst, u32 totalSize, u32 componentCount, u32 groupSizeFactorLog2, DecodingContext* decodeCtx, DecompContext& decompCtx);

template <typename T>
void DecodeBlocks(T* dst, u32 totalSize, DecodingContext* decodeCtx, DecompContext& decompCtx) {
    static constexpr u32 MaxBlockSize = 0x40000;

    BufferView view;
    view.ptr = decompCtx.currentPos;
    view._08 = 0;
    view.offset = 0;

    for (u32 offset = 0; offset < totalSize; offset += MaxBlockSize) {
        const u32 blockSize = std::min(totalSize - offset, MaxBlockSize);
        GenDecodingTable(decodeCtx, decompCtx);
        DecodeTable(dst + offset, 1, blockSize, decodeCtx, view, decompCtx);
    }

    decompCtx.currentPos = view.ptr + view.offset;
}

template void DecodeBlocks<u8>(u8* dst, u32 totalSize, DecodingContext* decodeCtx, DecompContext& decompCtx);
template void DecodeBlocks<u16>(u16* dst, u32 totalSize, DecodingContext* decodeCtx, DecompContext& decompCtx);
    
} // namespace mc