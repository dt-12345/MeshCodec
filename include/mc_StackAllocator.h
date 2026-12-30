#pragma once

#include "mc_Types.h"

#include <utility>

namespace mc {

struct BlockInfo {
    u64 data;

    u32 GetPrevAllocStartOffset() const {
        return data & 0x7fffffff;
    }

    u32 GetPrevAllocEndOffset() const {
        return data >> 0x1f & 0xffff;
    }

    bool NeedsCoalescing() const {
        return data >> 0x2f != 0;
    }

    void SetNeedsCoalescing() {
        data |= (1ull << 0x2f);
    }
};

struct MemBlock {
    BlockInfo* GetBlockInfo() {
        return reinterpret_cast<BlockInfo*>(reinterpret_cast<uintptr_t>(this) - 0x8);
    }
};

class StackAllocator {
public:
    StackAllocator(void* mem, size_t memSize, u64 type) : 
        mMemory(reinterpret_cast<u8*>(mem)), mMemorySize(memSize), mMemoryOffset(0),
        mLastAllocationStart(0), mPeakMemoryUsage(0), mAllocatorType(type) {}

    ~StackAllocator() = default;

    void* Alloc(size_t size, s64 alignment);
    void Free(void* ptr);

    template <typename T, typename... Args>
    T* Create(Args&&... args) {
        void* ptr = Alloc(sizeof(T), alignof(T));
        return new (ptr) T(std::forward<Args>(args)...);
    }

    size_t GetPeakMemoryUsage() const {
        return mPeakMemoryUsage;
    }

private:
    u8* mMemory;
    size_t mMemorySize;
    size_t mMemoryOffset;           // offset to the top of the last allocation in the stack
    size_t mLastAllocationStart;    // offset to the start of the last allocation in the stack
    size_t mPeakMemoryUsage;
    [[maybe_unused]] u64 mAllocatorType;
};

} // namespace mc