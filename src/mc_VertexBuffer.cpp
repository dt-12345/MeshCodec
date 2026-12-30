#include "mc_DecompContext.h"
#include "mc_Entropy.h"
#include "mc_MeshOptimizer.h"
#include "mc_StackAllocator.h"
#include "mc_VertexBuffer.h"

namespace mc {

void VertexBuffer::ReadVertexBlockGroup(DecompContext& ctx, VertexDecompressor* decompressor, s32 attrCount) {
    groupMask = ctx.bitStream0.ReadBackwards(attrCount);

    if (groupMask == 0) {
        stage = 1;
        return;
    }

    stage = ctx.bitStream0.ReadBackwards(1);
    if (stage == 1)
        return;
    
    u32 count = Popcount(groupMask);
    blockSizes.vertexCountStreamSize = meshopt::decodeVByte(ctx.currentPos);
    blockSizes.bitStreamSize = meshopt::decodeVByte(ctx.currentPos);
    blockSizes.backrefCountStreamSize = blockSizes.vertexCountStreamSize - count;
    blockSizes.backrefOffsetStreamSize = blockSizes.vertexCountStreamSize - ctx.bitStream0.ReadBackwards(0x20 - Clz(count));

    if (blockSizes.vertexCountStreamSize < 1) {
        decodeStreams.vertexCountStream = reinterpret_cast<u8*>(&decodeStreams.vertexCountStream);
    } else {
        allocations.vertexCountStream = decompressor->ProcessBlock(decodeStreams.vertexCountStream, ElementType::U8, 1, blockSizes.vertexCountStreamSize, 0, ctx);
    }
    if (blockSizes.backrefCountStreamSize < 1) {
        decodeStreams.backrefCountStream = reinterpret_cast<u8*>(&decodeStreams.backrefCountStream);
    } else {
        allocations.backrefCountStream = decompressor->ProcessBlock(decodeStreams.backrefCountStream, ElementType::U8, 1, blockSizes.backrefCountStreamSize, 0, ctx);
    }
    if (blockSizes.backrefOffsetStreamSize < 1) {
        decodeStreams.backrefOffsetStream = reinterpret_cast<u8*>(&decodeStreams.backrefOffsetStream);
    } else {
        allocations.backrefOffsetStream = decompressor->ProcessBlock(decodeStreams.backrefOffsetStream, ElementType::U16, 1, blockSizes.backrefOffsetStreamSize, 0, ctx);
    }
    if (blockSizes.bitStreamSize < 1) {
        decodeStreams.bitStream = reinterpret_cast<u8*>(&decodeStreams.bitStream);
    } else {
        allocations.bitStream = decompressor->ProcessBlock(decodeStreams.bitStream, ElementType::U8, 1, blockSizes.bitStreamSize, 0xf, ctx);
    }

    bitStream = BitStreamReader(reinterpret_cast<u64*>(decodeStreams.bitStream), BitStreamReader::Direction::Forwards);
}

void VertexBuffer::Reset(StackAllocator* allocator) {
    if (stage == 0) {
        allocator->Free(allocations.bitStream);
        allocator->Free(allocations.backrefOffsetStream);
        allocator->Free(allocations.backrefCountStream);
        allocator->Free(allocations.vertexCountStream);   
    }
    
    stage = 2;
    groupMask = 0;
}

u32 VertexBuffer::ProcessVertexBlockGroup(VertexDecodeGroup** outGroups, u32* groupCount, DecompContext& ctx, VertexDecompressor* decompressor,
                                                    VertexStreamContext& streamCtx, s32 vertexCount, StackAllocator* allocator) {
    u32 oldMask = groupMask;
    groupMask >>= 1;
    if ((oldMask & 1) == 0) {
        currentGroup.rawCount = vertexCount & 0xffff;
        currentGroup.copyCount = vertexCount >> 0x10;
        currentGroup.backRefOffset = 0;
        *outGroups = &currentGroup;
        *groupCount = 1;
        return vertexCount;
    }

    /*
    struct AttributeFlags {
        u32 componentCount      : 3;
        u32 unk                 : 2; // some scale thing? becomes a left shift
        u32 padding             : 3;
        u32 componentbitSize    : 8;
        u32 attributeBitSize    : 8;
        u32 stride              : 8;
    };
    */
    u32 attrFlags = streamCtx.attrFlags[streamCtx.attrIndex];
    u32 unk = attrFlags >> 3 & 3;
    u32 sizeBytes = (((attrFlags >> 8 & 0xff) + 7) >> 3) * (attrFlags & 7);
    u32 format = sizeBytes > 5 ? 1 : (sizeBytes < 3 ? 3 : 2);

    if (stage == 0) {
        if (oldMask < 2) {
            numGroups = blockSizes.vertexCountStreamSize;
        } else {
            numGroups = meshopt::decodeVByte(ctx.currentPos);
            blockSizes.vertexCountStreamSize -= numGroups;
        }
        
        if (numGroups == 0) {
            groups = nullptr;
        } else {
            groups = reinterpret_cast<VertexDecodeGroup*>(allocator->Alloc(numGroups * sizeof(VertexDecodeGroup), 8));
        }

        u32 vertCount = Parse(groups, numGroups, decodeStreams, bitStream, attrFlags >> 0x18, unk, format, vertexCount);

        *outGroups = groups;
        *groupCount = numGroups;
        return vertCount;
    } else {
        if (stage != 1)
            return 0;
        blockSizes.vertexCountStreamSize = meshopt::decodeVByte(ctx.currentPos);
        numGroups = blockSizes.vertexCountStreamSize;
        blockSizes.bitStreamSize = meshopt::decodeVByte(ctx.currentPos);
        blockSizes.backrefCountStreamSize = blockSizes.vertexCountStreamSize - 1;
        blockSizes.backrefOffsetStreamSize = blockSizes.vertexCountStreamSize - ctx.bitStream0.ReadBackwards(1);

        if (blockSizes.vertexCountStreamSize < 1) {
            decodeStreams.vertexCountStream = reinterpret_cast<u8*>(&decodeStreams.vertexCountStream);
            allocations.vertexCountStream = nullptr;
        } else {
            groups = reinterpret_cast<VertexDecodeGroup*>(allocator->Alloc(numGroups * sizeof(VertexDecodeGroup), 8));
            allocations.vertexCountStream = decompressor->ProcessBlock(decodeStreams.vertexCountStream, ElementType::U8, 1, blockSizes.vertexCountStreamSize, 0, ctx);
        }
        if (blockSizes.backrefCountStreamSize < 1) {
            decodeStreams.backrefCountStream = reinterpret_cast<u8*>(&decodeStreams.backrefCountStream);
            allocations.backrefCountStream = nullptr;
        } else {
            allocations.backrefCountStream = decompressor->ProcessBlock(decodeStreams.backrefCountStream, ElementType::U8, 1, blockSizes.backrefCountStreamSize, 0, ctx);
        }
        if (blockSizes.backrefOffsetStreamSize < 1) {
            decodeStreams.backrefOffsetStream = reinterpret_cast<u8*>(&decodeStreams.backrefOffsetStream);
            allocations.backrefOffsetStream = nullptr;
        } else {
            allocations.backrefOffsetStream = decompressor->ProcessBlock(decodeStreams.backrefOffsetStream, ElementType::U16, 1, blockSizes.backrefOffsetStreamSize, 0, ctx);
        }
        if (blockSizes.bitStreamSize < 1) {
            decodeStreams.bitStream = reinterpret_cast<u8*>(&decodeStreams.bitStream);
            allocations.bitStream = nullptr;
        } else {
            allocations.bitStream = decompressor->ProcessBlock(decodeStreams.bitStream, ElementType::U8, 1, blockSizes.bitStreamSize, 0xf, ctx);
        }

        bitStream = BitStreamReader(reinterpret_cast<u64*>(decodeStreams.bitStream), BitStreamReader::Direction::Forwards);

        u32 vertCount = Parse(groups, numGroups, decodeStreams, bitStream, attrFlags >> 0x18, unk, format, vertexCount);

        allocator->Free(allocations.bitStream);
        allocator->Free(allocations.backrefOffsetStream);
        allocator->Free(allocations.backrefCountStream);
        allocator->Free(allocations.vertexCountStream);

        *outGroups = groups;
        *groupCount = numGroups;
        return vertCount;
    }
}

void VertexBuffer::FinishGroupProcessing(StackAllocator* allocator) {
    if ((stage == 0 || stage == 1) && groups) {
        allocator->Free(groups);
        groups = nullptr;
        numGroups = 0;
    }
}

} // namespace mc