#pragma once

#include "mc_IndexBuffer.h"

/*
Since I'm too lazy to do an entire fork of meshoptimizer and
since we're only doing decoding which uses just a small part
of it, we'll just keep the meshoptimizer stuff here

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

namespace mc {

u32 DecodeIndexBuffer2(void* dst, IndexFormat indexFormat, s32 indexCount, u32 baseIndex, u64* decodeBuf, u32 a6, u32 numCopied, u32 start, const u8*& src0, const u8*& src1);
u32 DecodeIndexBuffer3(void* dst, IndexFormat indexFormat, s32 indexCount, u32 baseIndex, u32 a5, u64* decodeBuf, u32 numCopied, u32 start, const u8*& src0, const u8*& src1);

} // namespace mc