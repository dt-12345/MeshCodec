#pragma once

#include "mc_VertexBuffer.h"

namespace mc {

enum class ElementType : u32 {
    U8 = 0,
    U16 = 1,
};

struct VertexStreamContext {
    u32 attrIndex;
    u64* indexBufferTable; // used to reference previously decoded triangles
    u32* vertexBufferTable; // used to reference previously decoded vertices
    u8* outputBuffer;
    DecompContext* decompContext;
    u32 attrFlags[15];
    u32 attrOffsets[15];
    u32 baseVertexIndex;
    u8 _padding[4];
    u32 vertexAlign;
    u32 attrCount;
    u32 totalVertexOutputSize;
    u32 vertexOutputSize;
    u32 maxAttrBitSize;
    u32 vertexBufferFlags[15];
    u8 localAttrOffsets[15];

    u32 GetOffset() const {
        return attrOffsets[attrIndex];
    }

    u32 GetStride() const {
        return attrFlags[attrIndex] >> 0x18 & 0xff;
    }

    u32 GetBitOffset() const {
        return attrFlags[attrIndex] >> 0x10 & 0xff;
    }

    u32 GetComponentSize() const {
        return attrFlags[attrIndex] >> 0x8 & 0xff;
    }

    // 0 = 8 bit, 1 = 16-bit, 2 = 32-bit
    // 32-bit can either be 10/10/10 uint or 32-bit float
    u32 GetPositionAttributeSizeType() const {
        return attrFlags[attrIndex] >> 3 & 3;
    }

    u32 GetComponentCount() const {
        return attrFlags[attrIndex] & 7;
    }

    u32 GetOffset(u32 index) const {
        return attrOffsets[index];
    }

    u32 GetStride(u32 index) const {
        return attrFlags[index] >> 0x18 & 0xff;
    }

    u32 GetBitOffset(u32 index) const {
        return attrFlags[index] >> 0x10 & 0xff;
    }

    u32 GetComponentSize(u32 index) const {
        return attrFlags[index] >> 0x8 & 0xff;
    }

    u32 GetPositionAttributeSizeType(u32 index) const {
        return attrFlags[index] >> 3 & 3;
    }

    u32 GetComponentCount(u32 index) const {
        return attrFlags[index] & 7;
    }
};

struct AttrStreamInfo {
    ElementType elementType; // decoding table element type
    s32 tableCount; // decoding table count
    s32 elementCount; // decoding table element count (per table)
};

// returns the number of input streams
using GetStreamInfoFunc = s32 (*)(AttrStreamInfo* info, u32 maxStreams, const u8*& pos, s32 componentCount, s32 componentBitSize, s32 vertexCount);
using DecodeAttributeFunc = void (*)(VertexStreamContext& ctx, s32 vertexCount, const VertexDecodeGroup* groups, u32 numGroups, u8** inputStreams, s32 numStreams);

extern GetStreamInfoFunc sAttributeGetStreamInfoFunctions[0x71];
extern DecodeAttributeFunc sAttributeDecodeFunctions[0x71];

void DecodeBackrefs(VertexStreamContext& ctx, s32 vertexCount [[maybe_unused]], const VertexDecodeGroup* groups, u32 numGroups);

} // namespace mc