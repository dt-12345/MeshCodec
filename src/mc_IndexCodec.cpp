#include "mc_IndexCodec.h"
#include "mc_MeshOptimizer.h"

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

u32 DecodeIndexBuffer2(void* dst, IndexFormat indexFormat, s32 indexCount, u32 baseIndex, u64* tbl, u32 a6, u32 numCopied [[maybe_unused]], u32 start, const u8*& src0, const u8*& src1) {
    // this probably should be split into two functions like with the above
    meshopt::VertexFifo vertexfifo;
    size_t vertexfifooffset = 0;
    u32 current = start - baseIndex;

    if (tbl) {
        u32 copied = a6 - baseIndex;
        u32 base = baseIndex - a6;
        if (indexFormat == IndexFormat::U16) {
            u16* outBuf = reinterpret_cast<u16*>(dst);

            u8 codetria = *src0++;
            u32 a;
            if (codetria == 0) {
                a = current++;
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else if (codetria > 0x40) {
                a = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else {
                a = vertexfifo[-static_cast<u32>(codetria) & 0x3f];
            }

            u8 codetrib = *src0++;
            u32 b;
            if (codetrib == 0) {
                b = current++;
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else if (codetrib > 0x40) {
                b = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else {
                b = vertexfifo[-static_cast<u32>(codetrib) & 0x3f];
            }

            u8 codetric = *src0++;
            u32 c;
            if (codetric == 0) {
                c = current++;
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else if (codetric > 0x40) {
                c = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else {
                c = vertexfifo[-static_cast<u32>(codetric) & 0x3f];
            }

            // could just use writeTriangle but I don't think this is actually a triangle
            outBuf[0] = a;
            outBuf[1] = b;
            outBuf[2] = c;

            current = (a != 0 || b != 1 || c != 2) ? current : 3;

            u64 unk = (1 << ((a & 0xf) << 2)) + (1 << ((b & 0xf) << 2)) + (1 << ((c & 0xf) << 2));
            if ((unk & 0x6666666666666666) == 0) {
                u32 maxAC = std::max(a, c);
                u32 max = std::max(maxAC, b);
                u32 val0 = (maxAC >= b) ? ((c >= a) ? c : b) : c;
                u32 val1 = (maxAC >= b) ? ((c >= a) ? a : b) : a;
                u32 unkValue = std::min(val1, val0);

                if (unkValue >= copied) {
                    tbl[base + max] = u64(max - val1) << 0x2b | u64(max - val0) << 0x16;
                }
            }

            if (indexCount < 4)
                return baseIndex + current;

            u32 flip = 0;
            for (s32 i = 3; i < indexCount; ++i) {
                u8 codetri = *src0++;
                u32 value;
                if (codetri == 0) {
                    value = current++;
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else if (codetri > 0x40) {
                    value = meshopt::decodeIndex(src1, current);
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else {
                    value = vertexfifo[-static_cast<u32>(codetri) & 0x3f];
                }
                outBuf[i] = value;

                unk += 1 << ((value & 0xf) << 2);
                u32 v0 = outBuf[i - 1 - flip];
                u32 v1 = outBuf[i - 1 - (flip ^ 1)];
                u32 v2 = outBuf[i - 3];

                bool unkCond = (unk & 0xeeeeeeeeeeeeeeee) != 0;
                unk += (-1 << ((v2 & 0xf) << 2));

                // idk wtf this condition is supposed to mean and I don't want to think through it
                if ((unkCond || v0 >= value || v1 > value) || (!unkCond && value >= v0 && (unkCond || value != v0) && value == v1)
                    || v2 > value || ((((!unkCond && value >= v0 && (unkCond || value != v0)) && value >= v1)
                    && (unkCond || !(value >= v0) || value == v0 || value != v1)) && value == v2)) {
                    if (!unkCond) {
                        u32 maxAB = std::max(value, v0);
                        u32 max = std::max(maxAB, v1);
                        u32 val0 = (maxAB >= v1) ? ((value >= v0) ? v1 : value) : v0;
                        u32 val1 = (maxAB >= v1) ? ((value >= v0) ? v0 : v1) : value;
                        u32 unkValue = std::min(val0, val1);

                        if (unkValue >= copied && (tbl[base + max] & 0x3fffff) == 0) {
                            tbl[base + max] = u64(max - val0) << 0x2b | u64(max - val1) << 0x16;
                        }
                    }
                } else {
                    u32 uVar2 = std::min(std::min(v0, v1), v2);
                    if (copied > uVar2) {
                        if (!unkCond) {
                            u32 maxAB = std::max(value, v0);
                            u32 max = std::max(maxAB, v1);
                            u32 val0 = (maxAB >= v1) ? ((value >= v0) ? v1 : value) : v0;
                            u32 val1 = (maxAB >= v1) ? ((value >= v0) ? v0 : v1) : value;
                            u32 unkValue = std::min(val0, val1);
    
                            if (unkValue >= copied && (tbl[base + max] & 0x3fffff) == 0) {
                                tbl[base + max] = u64(max - val0) << 0x2b | u64(max - val1) << 0x16;
                            }
                        }
                    } else {
                        tbl[base + value] = u64(value - v2) | u64(value - v0) << 0x16 | u64(value - v1) << 0x2b;
                    }
                }

                flip ^= 1;
            }
        } else {
            u32* outBuf = reinterpret_cast<u32*>(dst);

            u8 codetria = *src0++;
            u32 a;
            if (codetria == 0) {
                a = current++;
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else if (codetria > 0x40) {
                a = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else {
                a = vertexfifo[-static_cast<u32>(codetria) & 0x3f];
            }

            u8 codetrib = *src0++;
            u32 b;
            if (codetrib == 0) {
                b = current++;
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else if (codetrib > 0x40) {
                b = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else {
                b = vertexfifo[-static_cast<u32>(codetrib) & 0x3f];
            }

            u8 codetric = *src0++;
            u32 c;
            if (codetric == 0) {
                c = current++;
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else if (codetric > 0x40) {
                c = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else {
                c = vertexfifo[-static_cast<u32>(codetric) & 0x3f];
            }

            // could just use writeTriangle but I don't think this is actually a triangle
            outBuf[0] = a;
            outBuf[1] = b;
            outBuf[2] = c;

            current = (a != 0 || b != 1 || c != 2) ? current : 3;

            u64 unk = (1 << ((a & 0xf) << 2)) + (1 << ((b & 0xf) << 2)) + (1 << ((c & 0xf) << 2));
            if ((unk & 0x6666666666666666) == 0) {
                u32 maxAC = std::max(a, c);
                u32 max = std::max(maxAC, b);
                u32 val0 = (maxAC >= b) ? ((c >= a) ? c : b) : c;
                u32 val1 = (maxAC >= b) ? ((c >= a) ? a : b) : a;
                u32 unkValue = std::min(val1, val0);

                if (unkValue >= copied) {
                    tbl[base + max] = u64(max - val1) << 0x2b | u64(max - val0) << 0x16;
                }
            }

            if (indexCount < 4)
                return baseIndex + current;

            u32 flip = 0;
            for (s32 i = 3; i < indexCount; ++i) {
                u8 codetri = *src0++;
                u32 value;
                if (codetri == 0) {
                    value = current++;
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else if (codetri > 0x40) {
                    value = meshopt::decodeIndex(src1, current);
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else {
                    value = vertexfifo[-static_cast<u32>(codetri) & 0x3f];
                }
                outBuf[i] = value;

                unk += 1 << ((value & 0xf) << 2);
                u32 v0 = outBuf[i - 1 - flip];
                u32 v1 = outBuf[i - 1 - (flip ^ 1)];
                u32 v2 = outBuf[i - 3];

                bool unkCond = (unk & 0xeeeeeeeeeeeeeeee) != 0;
                unk += (-1 << ((v2 & 0xf) << 2));

                if ((unkCond || v0 >= value || v1 > value) || (!unkCond && value >= v0 && (unkCond || value != v0) && value == v1)
                    || v2 > value || ((((!unkCond && value >= v0 && (unkCond || value != v0)) && value >= v1)
                    && (unkCond || !(value >= v0) || value == v0 || value != v1)) && value == v2)) {
                    if (!unkCond) {
                        u32 maxAB = std::max(value, v0);
                        u32 max = std::max(maxAB, v1);
                        u32 val0 = (maxAB >= v1) ? ((value >= v0) ? v1 : value) : v0;
                        u32 val1 = (maxAB >= v1) ? ((value >= v0) ? v0 : v1) : value;
                        u32 unkValue = std::min(val0, val1);

                        if (unkValue >= copied && (tbl[base + max] & 0x3fffff) == 0) {
                            tbl[base + max] = u64(max - val0) << 0x2b | u64(max - val1) << 0x16;
                        }
                    }
                } else {
                    u32 uVar2 = std::min(std::min(v0, v1), v2);
                    if (copied > uVar2) {
                        if (!unkCond) {
                            u32 maxAB = std::max(value, v0);
                            u32 max = std::max(maxAB, v1);
                            u32 val0 = (maxAB >= v1) ? ((value >= v0) ? v1 : value) : v0;
                            u32 val1 = (maxAB >= v1) ? ((value >= v0) ? v0 : v1) : value;
                            u32 unkValue = std::min(val0, val1);
    
                            if (unkValue >= copied && (tbl[base + max] & 0x3fffff) == 0) {
                                tbl[base + max] = u64(max - val0) << 0x2b | u64(max - val1) << 0x16;
                            }
                        }
                    } else {
                        tbl[base + value] = u64(value - v2) | u64(value - v0) << 0x16 | u64(value - v1) << 0x2b;
                    }
                }

                flip ^= 1;
            }
        }
    } else {
        if (indexFormat == IndexFormat::U16) {
            u16* outBuf = reinterpret_cast<u16*>(dst);

            u8 codetria = *src0++;
            u32 a;
            if (codetria == 0) {
                a = current++;
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else if (codetria > 0x40) {
                a = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else {
                a = vertexfifo[-static_cast<u32>(codetria) & 0x3f];
            }

            u8 codetrib = *src0++;
            u32 b;
            if (codetrib == 0) {
                b = current++;
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else if (codetrib > 0x40) {
                b = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else {
                b = vertexfifo[-static_cast<u32>(codetrib) & 0x3f];
            }

            u8 codetric = *src0++;
            u32 c;
            if (codetric == 0) {
                c = current++;
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else if (codetric > 0x40) {
                c = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else {
                c = vertexfifo[-static_cast<u32>(codetric) & 0x3f];
            }

            // could just use writeTriangle but I don't think this is actually a triangle
            outBuf[0] = a;
            outBuf[1] = b;
            outBuf[2] = c;

            current = (a != 0 || b != 1 || c != 2) ? current : 3;

            if (indexCount < 4)
                return baseIndex + current;

            for (s32 i = 3; i < indexCount; ++i) {
                u8 codetri = *src0++;
                u32 value;
                if (codetri == 0) {
                    value = current++;
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else if (codetri > 0x40) {
                    value = meshopt::decodeIndex(src1, current);
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else {
                    value = vertexfifo[-static_cast<u32>(codetri) & 0x3f];
                }
                outBuf[i] = value;
            }
        } else {
            u32* outBuf = reinterpret_cast<u32*>(dst);

            u8 codetria = *src0++;
            u32 a;
            if (codetria == 0) {
                a = current++;
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else if (codetria > 0x40) {
                a = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, a, vertexfifooffset);
            } else {
                a = vertexfifo[-static_cast<u32>(codetria) & 0x3f];
            }

            u8 codetrib = *src0++;
            u32 b;
            if (codetrib == 0) {
                b = current++;
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else if (codetrib > 0x40) {
                b = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, b, vertexfifooffset);
            } else {
                b = vertexfifo[-static_cast<u32>(codetrib) & 0x3f];
            }

            u8 codetric = *src0++;
            u32 c;
            if (codetric == 0) {
                c = current++;
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else if (codetric > 0x40) {
                c = meshopt::decodeIndex(src1, current);
                meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
            } else {
                c = vertexfifo[-static_cast<u32>(codetric) & 0x3f];
            }

            // could just use writeTriangle but I don't think this is actually a triangle
            outBuf[0] = a;
            outBuf[1] = b;
            outBuf[2] = c;

            current = (a != 0 || b != 1 || c != 2) ? current : 3;

            if (indexCount < 4)
                return baseIndex + current;

            for (s32 i = 3; i < indexCount; ++i) {
                u8 codetri = *src0++;
                u32 value;
                if (codetri == 0) {
                    value = current++;
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else if (codetri > 0x40) {
                    value = meshopt::decodeIndex(src1, current);
                    meshopt::pushVertexFifo(vertexfifo, c, vertexfifooffset);
                } else {
                    value = vertexfifo[-static_cast<u32>(codetri) & 0x3f];
                }
                outBuf[i] = value;
            }
        }
    }

    return baseIndex + current;
}

u32 DecodeIndexBuffer3(void* dst, IndexFormat indexFormat, s32 indexCount, u32 baseIndex, u32 a5 [[maybe_unused]], u64* decodeBuf [[maybe_unused]], u32 numCopied [[maybe_unused]], u32 start, const u8*& src0, const u8*& src1) {
    meshopt::VertexFifo vertexfifo;
    size_t vertexfifooffset = 0;
    u32 current = start - baseIndex;
    
    if (indexFormat == IndexFormat::U16) {
        u16* outBuf = reinterpret_cast<u16*>(dst);
        
        if (indexCount > 0) {
            for (s32 i = 0; i < indexCount; ++i) {
                u8 codetri = *src0++;

                u32 value;
                if (codetri == 0) {
                    meshopt::pushVertexFifo(vertexfifo, current, vertexfifooffset);
                    value = current++;
                } else if (codetri < 0x41) {
                    value = vertexfifo[(vertexfifooffset - codetri) & 0x3f];
                } else {
                    value = meshopt::decodeIndex(src1, current);
                    meshopt::pushVertexFifo(vertexfifo, value, vertexfifooffset);
                }

                outBuf[i] = value;
            }
        }
    } else {
        u32* outBuf = reinterpret_cast<u32*>(dst);
        
        if (indexCount > 0) {
            for (s32 i = 0; i < indexCount; ++i) {
                u8 codetri = *src0++;

                u32 value;
                if (codetri == 0) {
                    meshopt::pushVertexFifo(vertexfifo, current, vertexfifooffset);
                    value = current++;
                } else if (codetri < 0x41) {
                    value = vertexfifo[(vertexfifooffset - codetri) & 0x3f];
                } else {
                    value = meshopt::decodeIndex(src1, current);
                    meshopt::pushVertexFifo(vertexfifo, value, vertexfifooffset);
                }

                outBuf[i] = value;
            }
        }
    }

    return baseIndex + current;
}

} // namespace mc