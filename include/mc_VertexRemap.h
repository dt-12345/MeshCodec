#pragma once

#include "mc_Types.h"

namespace mc {

struct DecompContext;
class VertexDecompressor;

// I'm reusing these same structs for the vertex table since there's also four streams there but the data in them is different
struct AllocationSet {
    void* vertexCountStream;
    void* backrefCountStream;
    void* backrefOffsetStream;
    void* bitStream;
};

struct VertexDecodingStreamSet {
    u8* vertexCountStream; // array of u8s -> if < 0x10, then represents the number of vertices, else an index into the vertex decoding table
    u8* backrefCountStream; // array of u8s -> if < 0x10, then represents the number of backreferences, else an index into the vertex decoding table
    u8* backrefOffsetStream;
    u8* bitStream;
};

struct VertexDecodingStreamSizes {
    s32 vertexCountStreamSize;
    s32 backrefCountStreamSize;
    s32 backrefOffsetStreamSize;
    s32 bitStreamSize;
};

struct VertexInfoTableInfo {
    u32 _00;
    u32 _04;
    u32 _08;
    u32 _0c;
    u32* _10;
};

void ReadVertexInfoTableBlock(VertexDecodingStreamSet& streams, VertexDecodingStreamSizes& sizes, AllocationSet& allocations, u32 a4, DecompContext& ctx, VertexDecompressor* decompressor);
void DecodeVertexInfoTable(u32* tbl, s32 numVertices, VertexDecodingStreamSet& inputStreams, VertexDecodingStreamSizes& inputStreamSizes, u32 a5, VertexInfoTableInfo& a6, s32 baseVertex);

} // namespace mc