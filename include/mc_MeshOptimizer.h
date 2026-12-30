#pragma once

#include "mc_IndexBuffer.h"

/*
See https://github.com/zeux/meshoptimizer/blob/master/src/indexcodec.cpp
*/

/**
 * meshoptimizer - version 0.22
 *
 * Copyright (C) 2016-2025, by Arseny Kapoulkine (arseny.kapoulkine@gmail.com)
 * Report bugs and download new versions at https://github.com/zeux/meshoptimizer
 *
 * This library is distributed under the MIT License. See notice at the end of this file.
 */

namespace meshopt {

inline mc::u32 decodeVByte(const mc::u8*& data) {
    mc::u8 lead = *data++;

    if (lead < 0x80)
        return lead;

    mc::u32 result = lead & 0x7f;

    for (;;) {
        mc::u8 group = *data++;
        /*
        Nintendo inverts the byte order here, meshoptimizer normally would do:
        result |= u32(group & 0x7f) << shift;
        where each subsequent byte is more significant than the previous
        */
        result = mc::u32(group & 0x7f) | result << 7;

        if (group < 0x80)
            break;
    }

    return result;
}

// modified so that it returns the read size and the value is now a parameter
inline mc::u32 decodeVByte(const mc::u8*& data, mc::u32* output) {
    mc::u8 lead = *data++;

    if (lead < 0x80)
        return lead;

    mc::u32 result = lead & 0x7f;
    mc::u32 size = 1;

    for (;;) {
        mc::u8 group = *data++;
        result = mc::u32(group & 0x7f) | result << 7;
        ++size;

        if (group < 0x80)
            break;
    }

    *output = result;

    return size;
}

// so tell me why nintendo decided to randomly use the original version of this in one singular place
inline mc::u32 decodeVByteReversed(const mc::u8*& data) {
    mc::u8 lead = *data++;

    if (lead < 0x80)
        return lead;

    mc::u32 result = lead & 0x7f;
    mc::u32 shift = 7;

    for (;;) {
        mc::u8 group = *data++;
        result += (mc::u32(group & 0x7f) << shift);
        shift += 7;

        if (group < 0x80)
            break;
    }

    return result;
}

// Nintendo uses a different fifo queue
// TriangleFifo is an array of groups of 4 u32s which are essentially two interlocking arrays
using TriangleFifo = mc::u32[16][4];
using VertexFifo = mc::u32[64];

inline const mc::u8 kCodeAuxEncodingTable[16] = {
    0x00, 0x76, 0x87, 0x56, 0x67, 0x78, 0xa9, 0x86, 0x65, 0x89, 0x68, 0x98, 0x01, 0x69,
    0, 0, // last two entries aren't used for encoding
};

inline void pushVertexFifo(TriangleFifo fifo, mc::u32 v, size_t& offset, mc::s32 cond = 1) {
	fifo[offset][3] = v;
	offset = (offset + cond) & 0xf;
}

inline void pushVertexFifo(VertexFifo fifo, mc::u32 v, size_t& offset) {
	fifo[offset] = v;
	offset = (offset + 1) & 0x3f;
}

inline void pushTriangleFifo(TriangleFifo fifo, mc::u32 a, mc::u32 b, mc::u32 c, size_t& offset) {
    fifo[offset][0] = a;
    fifo[offset][1] = b;
    fifo[offset][2] = c;
    offset = (offset + 1) & 0xf;
}

template <typename T>
inline void writeTriangle(T* dst, mc::u32 a, mc::u32 b, mc::u32 c) {
    dst[0] = static_cast<T>(a);
    dst[1] = static_cast<T>(b);
    dst[2] = static_cast<T>(c);
}

inline mc::u32 decodeVByteFixed(const mc::u8*& data) {
    mc::u32 raw = *reinterpret_cast<const mc::u32*>(data);
    mc::u32 result = raw & 0x7f;

    ++data;
    if (raw >> 7 & 1) {
        ++data;
        result |= raw >> 1 & 0x3f80;
        if (raw >> 0xf & 1) {
            ++data;
            result |= raw >> 2 & 0x3fc000;
        }
    }

    return result;
}

inline mc::u32 decodeIndexFixed(const mc::u8*& data, mc::u32 last) {
	mc::u32 v = decodeVByteFixed(data);
	mc::u32 d = (v >> 1) ^ -mc::s32(v & 1);

	return last + d;
}

inline mc::u32 decodeIndex(const mc::u8*& data, mc::u32 last) {
    mc::u32 v = decodeVByte(data);
    mc::u32 d = (v >> 1) ^ -mc::s32(v & 1);

    return last + d;
}

} // namespace meshopt

namespace mc {

inline constexpr u32 cVertexGroupEncodingTable[26][2] = {
    // each entry is { bitCount, baseCount }
    // bitCount is the number of bits to read from the stream to find the number of additional vertices in the group
    // baseCount is the base number of vertices in the group
    { 1, 0 }, { 1, 2 }, { 1, 4 }, { 1, 6 }, { 2, 8 }, { 2, 0xc }, { 3, 0x10 }, { 3, 0x18 },
    { 4, 0x20 }, { 5, 0x30 }, { 6, 0x50 }, { 7, 0x90 }, { 8, 0x110 }, { 9, 0x210 }, { 0xa, 0x410 },
    { 0xb, 0x810 }, { 0xc, 0x1010 }, { 0xd, 0x2010 }, { 0xe, 0x4010 }, { 0xf, 0x8010 }, { 0x10, 0x10010 },
    { 0x12, 0x20010 }, { 0x14, 0x60010 }, { 0x18, 0x160010 }, { 0x1c, 0x116010 }, { 0, 0x11160010 },
};

class BitStreamReader;
struct VertexDecodeGroup;
struct VertexDecodingStreamSet;

u32 DecodeIndexBuffer0_WithTable(void* dst, s32 indexCount, u32 baseIndex, u64* tbl, u32 copied, u32 remaining, const u8*& src0, const u8*& src1, IndexFormat format);
u32 DecodeIndexBuffer0_WithoutTable(void* dst, s32 indexCount, u32 baseIndex, const u8*& src0, const u8*& src1, IndexFormat format);
u32 Parse(VertexDecodeGroup* groups, s32 count, VertexDecodingStreamSet& inputStreams, BitStreamReader& bitStream, u32 stride, u32 a6, u32 format, u32 a8);

} // namespace mc
