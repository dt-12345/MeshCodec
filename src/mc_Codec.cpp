#include "mc_Codec.h"

namespace mc {

CodecBase* CreateCodec(CodecType type, StackAllocator* allocator) {
    switch (type) {
        case CodecType::MeshCodec:
            return MeshCodec::Create(allocator);
        case CodecType::ZStandard:
            return ZStdCodec::Create(allocator);
        case CodecType::Null:
        default:
            return NullCodec::Create(allocator);
    }
}

} // namespace mc