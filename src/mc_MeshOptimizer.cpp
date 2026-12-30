#include "mc_BitStream.h"
#include "mc_MeshOptimizer.h"
#include "mc_VertexBuffer.h"
#include "mc_VertexRemap.h"

#include <algorithm>

/**
 * meshoptimizer - version 0.22
 *
 * Copyright (C) 2016-2025, by Arseny Kapoulkine (arseny.kapoulkine@gmail.com)
 * Report bugs and download new versions at https://github.com/zeux/meshoptimizer
 *
 * This library is distributed under the MIT License. See notice at the end of this file.
 */

namespace mc {

// note to self: remember to update the table-less version if ever updating this one
u32 DecodeIndexBuffer0_WithTable(void* dst, s32 indexCount, u32 baseIndex, u64* tbl, u32 copied, u32 remaining [[maybe_unused]], const u8*& src0, const u8*& src1, IndexFormat format) {
    constexpr u32 fecmax = 0xf;

    meshopt::TriangleFifo trigfifo;
    size_t trigfifooffset = 0;
    size_t vertexfifooffset = 0;

    u32 next = baseIndex;
    u32 last = baseIndex;

    // this is effectively meshopt_decodeIndexBuffer but with some modifications
    if (format == IndexFormat::U16) {
        u16* outBuf = reinterpret_cast<u16*>(dst);

        if (indexCount > 2) {
            for (u32 i = indexCount / 3; i != 0; --i) {
                u8 codetri = *src0++;

                if (codetri < 0xf0) {
                    s32 fe = codetri >> 4;
                    s32 fec = codetri & 0xf;

                    u32 a = trigfifo[(trigfifooffset - 1 - fe) & 0xf][0];
                    u32 b = trigfifo[(trigfifooffset - 1 - fe) & 0xf][1];
                    u32 unk = trigfifo[(trigfifooffset - 1 - fe) & 0xf][2];

                    if (fec == fecmax) {
                        u32 c = meshopt::decodeIndexFixed(src1, last);
                        last = c;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxAB = std::max(a, b);
                        u32 max = std::max(maxAB, c);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxAB > c) {
                                tbl[max] = u64(max - (max != a ? a : c)) << 0x2b | u64(max - (max != a ? c : b)) << 0x16;
                            } else {
                                tbl[max] = u64(max >= unk ? max - unk : 0) | u64(max - a) << 0x16 | u64(max - b) << 0x2b;
                            }
                        }
                    } else {
                        u32 cf = trigfifo[(vertexfifooffset - 1 - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;
                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxAB = std::max(a, b);
                        u32 max = std::max(maxAB, c);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxAB > c) {
                                tbl[max] = u64(max - (max != a ? a : c)) << 0x2b | u64(max - (max != a ? c : b)) << 0x16;
                            } else {
                                tbl[max] = u64(max >= unk ? max - unk : 0) | u64(max - a) << 0x16 | u64(max - b) << 0x2b;
                            }
                        }
                    }
                } else {
                    if (codetri < 0xfe) {
                        u8 codeaux = meshopt::kCodeAuxEncodingTable[codetri & 0xf];

                        u32 a = next++;

                        u32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;
                        
                        u32 feb0 = 0xd001u >> (codetri & 0xf) & 1; // idk how this works
                        u32 bf = trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 b = (feb0 != 0) ? next : bf;
                        next += feb0;
                        
                        u32 cf = trigfifo[(vertexfifooffset - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;

                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, feb0);
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxBC = std::max(b, c);
                        u32 max = std::max(maxBC, a);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxBC >= a) {
                                tbl[max] = u64(max - (c >= b ? b : a)) << 0x2b | u64(max - (c >= b ? a : c)) << 0x16;
                            } else {
                                tbl[max] = u64(max - c) << 0x2b | u64(max - b) << 0x16;
                            }
                        }
                    } else {
                        u8 codeaux = *src1++;

                        if (codeaux == 0) {
                            next = 0;
                            last = 0;
                        }

                        s32 fea = static_cast<s32>(codetri == 0xfe);
                        s32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;

                        u32 a = codeaux ? next : 0;
                        next += fea;

                        u32 b = (feb == 0) ? next++ : trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 c = (fec == 0) ? next++ : trigfifo[(vertexfifooffset - fec) & 0xf][3];

                        if (!fea)
                            last = a = meshopt::decodeIndexFixed(src1, last);
                        
                        if (feb == 0xf)
                            last = b = meshopt::decodeIndexFixed(src1, last);
                        
                        if (fec == 0xf)
                            last = c = meshopt::decodeIndexFixed(src1, last);
                        
                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, (feb == 0) | (feb == 0xf));
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, (fec == 0) | (fec == 0xf));

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxBC = std::max(b, c);
                        u32 max = std::max(maxBC, a);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxBC >= a) {
                                tbl[max] = u64(max - (c >= b ? b : a)) << 0x2b | u64(max - (c >= b ? a : c)) << 0x16;
                            } else {
                                tbl[max] = u64(max - c) << 0x2b | u64(max - b) << 0x16;
                            }
                        }
                    }
                }
                outBuf += 3;
            }
        }
    } else {
        u32* outBuf = reinterpret_cast<u32*>(dst);

        if (indexCount > 2) {
            for (u32 i = indexCount / 3; i != 0; --i) {
                u8 codetri = *src0++;

                if (codetri < 0xf0) {
                    s32 fe = codetri >> 4;
                    s32 fec = codetri & 0xf;

                    u32 a = trigfifo[(trigfifooffset - 1 - fe) & 0xf][0];
                    u32 b = trigfifo[(trigfifooffset - 1 - fe) & 0xf][1];
                    u32 unk = trigfifo[(trigfifooffset - 1 - fe) & 0xf][2];

                    if (fec == fecmax) {
                        u32 c = meshopt::decodeIndexFixed(src1, last);
                        last = c;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxAB = std::max(a, b);
                        u32 max = std::max(maxAB, c);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxAB > c) {
                                tbl[max] = u64(max - (max != a ? a : c)) << 0x2b | u64(max - (max != a ? c : b)) << 0x16;
                            } else {
                                tbl[max] = u64(max >= unk ? max - unk : 0) | u64(max - a) << 0x16 | u64(max - b) << 0x2b;
                            }
                        }
                    } else {
                        u32 cf = trigfifo[(vertexfifooffset - 1 - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;
                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxAB = std::max(a, b);
                        u32 max = std::max(maxAB, c);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxAB > c) {
                                tbl[max] = u64(max - (max != a ? a : c)) << 0x2b | u64(max - (max != a ? c : b)) << 0x16;
                            } else {
                                tbl[max] = u64(max >= unk ? max - unk : 0) | u64(max - a) << 0x16 | u64(max - b) << 0x2b;
                            }
                        }
                    }
                } else {
                    if (codetri < 0xfe) {
                        u8 codeaux = meshopt::kCodeAuxEncodingTable[codetri & 0xf];

                        u32 a = next++;

                        u32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;
                        
                        u32 feb0 = 0xd001u >> (codetri & 0xf) & 1; // idk how this works
                        u32 bf = trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 b = (feb0 != 0) ? next : bf;
                        next += feb0;
                        
                        u32 cf = trigfifo[(vertexfifooffset - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;

                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, feb0);
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxBC = std::max(b, c);
                        u32 max = std::max(maxBC, a);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxBC >= a) {
                                tbl[max] = u64(max - (c >= b ? b : a)) << 0x2b | u64(max - (c >= b ? a : c)) << 0x16;
                            } else {
                                tbl[max] = u64(max - c) << 0x2b | u64(max - b) << 0x16;
                            }
                        }
                    } else {
                        u8 codeaux = *src1++;

                        if (codeaux == 0) {
                            next = 0;
                            last = 0;
                        }

                        s32 fea = static_cast<s32>(codetri == 0xfe);
                        s32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;

                        u32 a = codeaux ? next : 0;
                        next += fea;

                        u32 b = (feb == 0) ? next++ : trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 c = (fec == 0) ? next++ : trigfifo[(vertexfifooffset - fec) & 0xf][3];

                        if (!fea)
                            last = a = meshopt::decodeIndexFixed(src1, last);
                        
                        if (feb == 0xf)
                            last = b = meshopt::decodeIndexFixed(src1, last);
                        
                        if (fec == 0xf)
                            last = c = meshopt::decodeIndexFixed(src1, last);
                        
                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, (feb == 0) | (feb == 0xf));
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, (fec == 0) | (fec == 0xf));

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);

                        u32 maxBC = std::max(b, c);
                        u32 max = std::max(maxBC, a);
                        if (max >= copied && (tbl[max] & 0x3fffff) == 0) {
                            if (maxBC >= a) {
                                tbl[max] = u64(max - (c >= b ? b : a)) << 0x2b | u64(max - (c >= b ? a : c)) << 0x16;
                            } else {
                                tbl[max] = u64(max - c) << 0x2b | u64(max - b) << 0x16;
                            }
                        }
                    }
                }
                outBuf += 3;
            }
        }
    }

    return next;
}

u32 DecodeIndexBuffer0_WithoutTable(void* dst, s32 indexCount, u32 baseIndex, const u8*& src0, const u8*& src1, IndexFormat format) {
    constexpr u32 fecmax = 0xf;

    meshopt::TriangleFifo trigfifo;
    size_t trigfifooffset = 0;
    size_t vertexfifooffset = 0;

    u32 next = baseIndex;
    u32 last = baseIndex;

    if (format == IndexFormat::U16) {
        u16* outBuf = reinterpret_cast<u16*>(dst);

        if (indexCount > 2) {
            for (u32 i = indexCount / 3; i != 0; --i) {
                u8 codetri = *src0++;

                if (codetri < 0xf0) {
                    s32 fe = codetri >> 4;
                    s32 fec = codetri & 0xf;

                    u32 a = trigfifo[(trigfifooffset - 1 - fe) & 0xf][0];
                    u32 b = trigfifo[(trigfifooffset - 1 - fe) & 0xf][1];

                    if (fec == fecmax) {
                        u32 c = meshopt::decodeIndexFixed(src1, last);
                        last = c;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    } else {
                        u32 cf = trigfifo[(vertexfifooffset - 1 - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;
                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    }
                } else {
                    if (codetri < 0xfe) {
                        u8 codeaux = meshopt::kCodeAuxEncodingTable[codetri & 0xf];

                        u32 a = next++;

                        u32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;
                        
                        u32 feb0 = 0xd001u >> (codetri & 0xf) & 1; // idk how this works
                        u32 bf = trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 b = (feb0 != 0) ? next : bf;
                        next += feb0;
                        
                        u32 cf = trigfifo[(vertexfifooffset - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;

                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, feb0);
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    } else {
                        u8 codeaux = *src1++;

                        if (codeaux == 0) {
                            next = 0;
                            last = 0;
                        }

                        s32 fea = static_cast<s32>(codetri == 0xfe);
                        s32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;

                        u32 a = codeaux ? next : 0;
                        next += fea;

                        u32 b = (feb == 0) ? next++ : trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 c = (fec == 0) ? next++ : trigfifo[(vertexfifooffset - fec) & 0xf][3];

                        if (!fea)
                            last = a = meshopt::decodeIndexFixed(src1, last);
                        
                        if (feb == 0xf)
                            last = b = meshopt::decodeIndexFixed(src1, last);
                        
                        if (fec == 0xf)
                            last = c = meshopt::decodeIndexFixed(src1, last);
                        
                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, (feb == 0) | (feb == 0xf));
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, (fec == 0) | (fec == 0xf));

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    }
                }
                outBuf += 3;
            }
        }
    } else {
        u32* outBuf = reinterpret_cast<u32*>(dst);

        if (indexCount > 2) {
            for (u32 i = indexCount / 3; i != 0; --i) {
                u8 codetri = *src0++;

                if (codetri < 0xf0) {
                    s32 fe = codetri >> 4;
                    s32 fec = codetri & 0xf;

                    u32 a = trigfifo[(trigfifooffset - 1 - fe) & 0xf][0];
                    u32 b = trigfifo[(trigfifooffset - 1 - fe) & 0xf][1];

                    if (fec == fecmax) {
                        u32 c = meshopt::decodeIndexFixed(src1, last);
                        last = c;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    } else {
                        u32 cf = trigfifo[(vertexfifooffset - 1 - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;
                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    }
                } else {
                    if (codetri < 0xfe) {
                        u8 codeaux = meshopt::kCodeAuxEncodingTable[codetri & 0xf];

                        u32 a = next++;

                        u32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;
                        
                        u32 feb0 = 0xd001u >> (codetri & 0xf) & 1; // idk how this works
                        u32 bf = trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 b = (feb0 != 0) ? next : bf;
                        next += feb0;
                        
                        u32 cf = trigfifo[(vertexfifooffset - fec) & 0xf][3];
                        u32 c = (fec == 0) ? next : cf;

                        s32 fec0 = static_cast<s32>(fec == 0);
                        next += fec0;

                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, feb0);
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, fec0);

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    } else {
                        u8 codeaux = *src1++;

                        if (codeaux == 0) {
                            next = 0;
                            last = 0;
                        }

                        s32 fea = static_cast<s32>(codetri == 0xfe);
                        s32 feb = codeaux >> 4;
                        s32 fec = codeaux & 0xf;

                        u32 a = codeaux ? next : 0;
                        next += fea;

                        u32 b = (feb == 0) ? next++ : trigfifo[(vertexfifooffset - feb) & 0xf][3];
                        u32 c = (fec == 0) ? next++ : trigfifo[(vertexfifooffset - fec) & 0xf][3];

                        if (!fea)
                            last = a = meshopt::decodeIndexFixed(src1, last);
                        
                        if (feb == 0xf)
                            last = b = meshopt::decodeIndexFixed(src1, last);
                        
                        if (fec == 0xf)
                            last = c = meshopt::decodeIndexFixed(src1, last);
                        
                        meshopt::writeTriangle(outBuf, a, b, c);

                        meshopt::pushVertexFifo(trigfifo, a, vertexfifooffset);
                        meshopt::pushVertexFifo(trigfifo, b, vertexfifooffset, (feb == 0) | (feb == 0xf));
                        meshopt::pushVertexFifo(trigfifo, c, vertexfifooffset, (fec == 0) | (fec == 0xf));

                        meshopt::pushTriangleFifo(trigfifo, b, a, c, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, c, b, a, trigfifooffset);
                        meshopt::pushTriangleFifo(trigfifo, a, c, b, trigfifooffset);
                    }
                }
                outBuf += 3;
            }
        }
    }
    
    return next;
}

u32 Parse(VertexDecodeGroup* groups, s32 count, VertexDecodingStreamSet& inputStreams, BitStreamReader& bitStream, u32 stride, u32 a6, u32 format, u32 totalVertexCount) {
    u8* vertexCountStream = inputStreams.vertexCountStream;
    u8* backrefCountStream = inputStreams.backrefCountStream;
    u16* backrefOffsetStream = reinterpret_cast<u16*>(inputStreams.backrefOffsetStream);

    VertexDecodeGroup* baseGroup = groups - 1;

    s32 totalRemaining = 0;
    s32 vertexCount = 0;
    if (count > 1) {
        u32 advanceIndex = 0;
        for (u32 i = count; i > 1; --i) {
            u8 codepoint = *vertexCountStream++;
            u32 vertCount = static_cast<u32>(codepoint);
            if (codepoint > 0xf)
                vertCount = cVertexGroupEncodingTable[codepoint - 0x10][1] + bitStream.ReadForwards(cVertexGroupEncodingTable[codepoint - 0x10][0]) + 0x10;
            
            codepoint = *backrefCountStream++;
            u32 backrefs = static_cast<u32>(codepoint);
            if (codepoint > 0xf)
                backrefs = cVertexGroupEncodingTable[codepoint - 0x10][1] + bitStream.ReadForwards(cVertexGroupEncodingTable[codepoint - 0x10][0]) + 0x10;

            u16 codepointo = *backrefOffsetStream++;
            u32 backrefIndex = static_cast<u32>(codepointo);
            s32 backrefOffset;
            if (codepointo > 2) {
                const u32 nbits = (codepointo - 3) & 0x1f;
                const u64 value = bitStream.ReadForwards(nbits);
                backrefOffset = (((codepointo - 3) >> 5) << a6) + ((nbits == 0 ? 0 : value) + ~(-1 << nbits)) * stride;
                baseGroup += advanceIndex + 1;
                advanceIndex = 0;
            } else {
                if (vertCount == 0)
                    ++backrefIndex;

                backrefOffset = (baseGroup - backrefIndex)->backRefOffset;
                baseGroup += (advanceIndex + 1) & -static_cast<u32>(backrefIndex != 0);
                advanceIndex = (advanceIndex + 1) & -static_cast<u32>(backrefIndex == 0);
            }

            groups->rawCount = vertCount;
            groups->copyCount = backrefs + format;
            groups->backRefOffset = backrefOffset;
            ++groups;

            totalRemaining += vertCount + backrefs + format;
            vertexCount += vertCount;
        }
    }

    u8 codepoint = *vertexCountStream++;
    u32 vertCount = static_cast<u32>(codepoint);
    if (codepoint > 0xf)
        vertCount = cVertexGroupEncodingTable[codepoint - 0x10][1] + bitStream.ReadForwards(cVertexGroupEncodingTable[codepoint - 0x10][0]) + 0x10;

    u32 backrefCount = 0;
    u32 backrefOffset = 0;
    if (vertCount + totalRemaining < totalVertexCount) {
        backrefCount = totalVertexCount - (vertCount + totalRemaining);
        u16 codepointo = *backrefOffsetStream++;
        u32 backrefIndex = static_cast<u32>(codepointo);
        if (codepointo < 3) {
            if (vertCount == 0)
                ++backrefIndex;
            
            backrefOffset = (baseGroup - backrefIndex)->backRefOffset;
        } else {
            const u32 nbits = (codepointo - 3) & 0x1f;
            const u64 value = bitStream.ReadForwards(nbits);
            backrefOffset = (((codepointo - 3) >> 5) << a6) + ((nbits == 0 ? 0 : value) + ~(-1 << nbits)) * stride;
        }
    }

    groups->rawCount = vertCount;
    groups->copyCount = backrefCount;
    groups->backRefOffset = backrefOffset;
    inputStreams.vertexCountStream = vertexCountStream;
    inputStreams.backrefCountStream = backrefCountStream;
    inputStreams.backrefOffsetStream = reinterpret_cast<u8*>(backrefOffsetStream);

    return vertCount + vertexCount;
}

} // namespace mc