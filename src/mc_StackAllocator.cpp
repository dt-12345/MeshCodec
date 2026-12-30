#include "mc_StackAllocator.h"
#include "mc_Codec.h"

#include <algorithm> // std::max
#include <cstdlib> // exit

#ifndef NDEBUG
#include <iostream>
#endif

namespace mc {

namespace detail {

void ExitWithDetail(const char* msg [[maybe_unused]], int line [[maybe_unused]]) {
#ifndef NDEBUG
    std::cerr << "Error in " << msg << " at line " << line << std::endl;
#endif
    exit(0); // they exit with code 0 even though this is a failure path but ok
}

} // detail

void* StackAllocator::Alloc(size_t size, s64 alignment) {
    if (size == 0)
        return nullptr;
    
    u64 start = (alignment + mMemoryOffset + 7) & -alignment;
    u64 end = start + size;
    if (end > mMemorySize)
        detail::ExitWithDetail(__FILE__, __LINE__); // yes Nintendo does this for some reason
    
    void* ptr = reinterpret_cast<void*>(mMemory + start);
    reinterpret_cast<MemBlock*>(ptr)->GetBlockInfo()->data = (start - mLastAllocationStart) | (start - mMemoryOffset) << 0x1f;
    mMemoryOffset = end;
    mLastAllocationStart = start;
    mPeakMemoryUsage = std::max(mPeakMemoryUsage, end);

    return ptr;
}

void StackAllocator::Free(void* ptr) {
    if (ptr == nullptr)
        return;
    
    MemBlock* block = reinterpret_cast<MemBlock*>(ptr);
    size_t startOffset = mLastAllocationStart;
    
    // when freeing, check if the allocation is the top of the current "stack"
    if (reinterpret_cast<void*>(mMemory + mLastAllocationStart) != ptr) {
        // mark block for later if not the most recent allocation
        block->GetBlockInfo()->SetNeedsCoalescing();
    } else {
        size_t memOffset = startOffset - block->GetBlockInfo()->GetPrevAllocEndOffset();
        startOffset -= block->GetBlockInfo()->GetPrevAllocStartOffset();
        BlockInfo* block = reinterpret_cast<MemBlock*>(mMemory + startOffset)->GetBlockInfo();
        // check previous blocks for blocks that can be combined
        if (startOffset != 0 && block->NeedsCoalescing()) {
            while (block->NeedsCoalescing()) {
                memOffset = startOffset;
                startOffset -= block->GetPrevAllocStartOffset();
                if (startOffset == 0)
                    break;
                block = reinterpret_cast<MemBlock*>(mMemory + startOffset)->GetBlockInfo();
            }
            memOffset -= block->GetPrevAllocEndOffset();
        }
        mMemoryOffset = memOffset;
        mLastAllocationStart = startOffset;
    }
}

} // namespace mc