#pragma once

#include "mc_VertexRemap.h"
#include "mc_BitStream.h"

namespace mc {

struct DecompContext;
class VertexDecompressor;
class StackAllocator;
struct VertexStreamContext;

struct VertexDecodeGroup {
    u32 vertexCount;
    u32 backRefOffset;

    u16 GetRawCount() const {
        return vertexCount & 0xffff;
    }

    u16 GetCopyCount() const {
        return vertexCount >> 0x10;
    }
};

struct VertexDecompContext {
    VertexDecodeGroup* groups;
    u32 numGroups;
    u32 stage; // 0 = reading group encoding info, 1 = decompressing group block, 2 = invalid
    u32 groupMask;
    VertexDecodingStreamSizes blockSizes;
    AllocationSet allocations;
    VertexDecodingStreamSet decodeStreams;
    BitStreamReader bitStream;
    VertexDecodeGroup currentGroup;

    // decompresses and/or decodes the input stream, after this, the stream needs to be parsed into vertex encoding info which is then decoded based on attribute format
    void ReadVertexBlockGroup(DecompContext& ctx, VertexDecompressor* decompressor, s32 attrCount);
    u32 ProcessVertexBlockGroup(VertexDecodeGroup** groups, u32* numGroups, DecompContext& ctx, VertexDecompressor* decompressor,
                                 VertexStreamContext& streamCtx, s32 vertexCount, StackAllocator* allocator);
    void FinishGroupProcessing(StackAllocator* allocator);
    void Reset(StackAllocator* allocator);
};

} // namespace mc