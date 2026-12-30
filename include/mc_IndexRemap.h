#pragma once

#include "mc_IndexDecompressor.h"
#include "mc_StackAllocator.h"

namespace mc {

void PostProcessIndexBuffer(void* outBuf, size_t size0 [[maybe_unused]], void* inBuf, size_t size1 [[maybe_unused]], s32 count, IndexFormat format, s32 numVertices, StackAllocator* allocator);

} // namespace mc