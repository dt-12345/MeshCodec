#include "mc_Codec.h"
#include "mc_DecompContext.h"
#include "mc_StackAllocator.h"

#include <algorithm>
#include <cstring>

namespace mc {

NullCodec* NullCodec::Create(StackAllocator* allocator) {
    return allocator->Create<NullCodec>();
}

void NullCodec::Initialize(const StreamContext* indexStream, const StreamContext* vertexStream, u32, StackAllocator* allocator [[maybe_unused]]) {
    mRemainingIndexSize = indexStream->size;
    mRemainingVertexSize = vertexStream->size;
    mIndexOutputBuffer = indexStream->stream;
    mVertexOutputBuffer = vertexStream->stream;
}

// untested because I have no test cases
void NullCodec::Decompress(DecompContext& ctx) {
    if (mRemainingIndexSize != 0) {
        u32 size = std::min(mRemainingIndexSize, 0x40000u);
        mRemainingIndexSize -= size;

        std::memcpy(mIndexOutputBuffer, ctx.currentPos, size);

        ctx.currentPos += size;
        mIndexOutputBuffer += size;
    } else {
        u32 size = std::min(mRemainingVertexSize, 0x40000u);
        mRemainingVertexSize -= size;

        std::memcpy(mVertexOutputBuffer, ctx.currentPos, size);

        ctx.currentPos += size;
        mVertexOutputBuffer += size;
    }
}

void NullCodec::Finalize() {}

} // namespace mc