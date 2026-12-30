#include "mc_DecompContext.h"
#include "mc_MeshOptimizer.h"
#include "mc_VertexDecompressor.h"
#include "mc_VertexRemap.h"

#include <cstring>

namespace mc {

void ReadVertexInfoTableBlock(VertexDecodingStreamSet& streams, VertexDecodingStreamSizes& sizes, AllocationSet& allocations, u32 a4 [[maybe_unused]], DecompContext& ctx, VertexDecompressor* decompressor) {
    s32 count = meshopt::decodeVByte(ctx.currentPos);
    if (count < 1) {
        sizes.vertexCountStreamSize = 0;
        sizes.backrefCountStreamSize = count;
        sizes.backrefOffsetStreamSize = count;
        sizes.bitStreamSize = 0;
        allocations.vertexCountStream = nullptr;
        streams.vertexCountStream = nullptr;
    } else {
        sizes.vertexCountStreamSize = meshopt::decodeVByte(ctx.currentPos);
        sizes.backrefCountStreamSize = count;
        sizes.backrefOffsetStreamSize = count;
        sizes.bitStreamSize = meshopt::decodeVByte(ctx.currentPos);
    }

    if (sizes.vertexCountStreamSize < 1) {
        streams.vertexCountStream = nullptr;
        allocations.vertexCountStream = nullptr;
    } else {
        allocations.vertexCountStream = decompressor->ProcessBlock(streams.vertexCountStream, ElementType::U8, 1, sizes.vertexCountStreamSize, 0, ctx);
    }
    if (sizes.backrefCountStreamSize < 1) {
        streams.backrefCountStream = nullptr;
        allocations.backrefCountStream = nullptr;
    } else {
        allocations.backrefCountStream = decompressor->ProcessBlock(streams.backrefCountStream, ElementType::U8, 1, sizes.backrefCountStreamSize, 0, ctx);
    }
    if (sizes.backrefOffsetStreamSize < 1) {
        streams.backrefOffsetStream = nullptr;
        allocations.backrefOffsetStream = nullptr;
    } else {
        allocations.backrefOffsetStream = decompressor->ProcessBlock(streams.backrefOffsetStream, ElementType::U8, 1, sizes.backrefOffsetStreamSize, 0, ctx);
    }
    if (sizes.bitStreamSize < 1) {
        streams.bitStream = nullptr;
        allocations.bitStream = nullptr;
    } else {
        allocations.bitStream = decompressor->ProcessBlock(streams.bitStream, ElementType::U8, 1, sizes.bitStreamSize, 0xf, ctx);
    }
}

void DecodeVertexInfoTable(u32* tbl, s32 numVertices, VertexDecodingStreamSet& inputStreams, VertexDecodingStreamSizes& inputStreamSizes, u32 a5 [[maybe_unused]], VertexInfoTableInfo& a6, s32 baseVertex) {
    u32 backRefOffsetCount = inputStreamSizes.backrefOffsetStreamSize;
    if (backRefOffsetCount == 0) {
        if (numVertices != 0) {
            std::memset(tbl, 0, numVertices * sizeof(u32));
            return;
        }
    } else {
        u32 indexAccumulator = a6._00;
        u32 unkCounter = a6._04;
        s32 copied = 0;
        if (backRefOffsetCount > 0) {
            u8* vertexCountStream = inputStreams.vertexCountStream;
            u8* indexStream = inputStreams.backrefCountStream;
            u8* fifoIndexStream = inputStreams.backrefOffsetStream;
            BitStreamReader reader(reinterpret_cast<u64*>(inputStreams.bitStream), BitStreamReader::Direction::Forwards);
            s32 lastIndex = -1;
            u32 mask = a6._0c;

            for (u32 i = backRefOffsetCount; i != 0; --i) {
                u8 codepoint = *indexStream++;
                s32 index = static_cast<s32>(codepoint);
                if (codepoint > 0xf)
                    index = cVertexGroupEncodingTable[codepoint - 0x10][1] + reader.ReadForwards(cVertexGroupEncodingTable[codepoint - 0x10][0]) + 0x10;
                
                codepoint = *fifoIndexStream++;
                s32 packedValue = static_cast<s32>(codepoint);
                if (codepoint > 0xf)
                    packedValue = cVertexGroupEncodingTable[codepoint - 0x10][1] + reader.ReadForwards(cVertexGroupEncodingTable[codepoint - 0x10][0]) + 0x10;

                index += lastIndex;
                lastIndex = index;
                s32 unkIndexValue = (-(packedValue & 1) ^ packedValue >> 1) + indexAccumulator;
                unkIndexValue += ((unkCounter + 1) & unkIndexValue >> 0x1f);
                indexAccumulator = unkIndexValue - (static_cast<s32>(unkCounter) >= unkIndexValue ? 0 : unkCounter + 1);
                u32 fifoIndex = indexAccumulator & mask;

                if (indexAccumulator == unkCounter) {
                    a6._10[fifoIndex] = ((index + baseVertex) * -8) | (*vertexCountStream++);
                    ++unkCounter;
                } else {
                    u32 count = index - copied;
                    if (count != 0) {
                        u32 extra = count & 7;
                        if (extra) {
                            for (; extra != 0; --extra)
                                tbl[copied++] = 0;
                            count = index - copied;
                        }
                        if (count > 7) {
                            for (u32 j = 0; j != count; j += 8) {
                                tbl[copied + j + 0] = 0;
                                tbl[copied + j + 1] = 0;
                                tbl[copied + j + 2] = 0;
                                tbl[copied + j + 3] = 0;
                                tbl[copied + j + 4] = 0;
                                tbl[copied + j + 5] = 0;
                                tbl[copied + j + 6] = 0;
                                tbl[copied + j + 7] = 0;
                            }
                        }
                    }
                    copied = index + 1;
                    tbl[lastIndex] = a6._10[fifoIndex] + (index + baseVertex) * 8;
                    a6._10[fifoIndex] = (index + baseVertex) * -8;
                }
            }
        }
        if (copied < numVertices) {
            std::memset(tbl + copied, 0, (numVertices - copied) * sizeof(u32));
        }
        a6._00 = indexAccumulator;
        a6._04 = unkCounter;
    }
}

} // namespace mc