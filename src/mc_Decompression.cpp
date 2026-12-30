#include "mc_Codec.h"
#include "mc_DecompContext.h"
#include "mc_Decompression.h"
#include "mc_Float.h"
#include "mc_MeshOptimizer.h"

namespace mc {

namespace detail {

// this should be at the end of the TU
CodecBase* CreateCodec(CodecType type, StackAllocator* allocator) {
    switch (type) {
        case CodecType::MeshCodec:
            return allocator->Create<MeshCodec>();
        case CodecType::ZStandard:
            return allocator->Create<ZStdCodec>();
        case CodecType::Null:
        default:
            return allocator->Create<NullCodec>();
    }
}

inline bool UnkValueIsValid(u32 value) {
    return value < 0x400;
}

} // detail

s32 CreateDecompressor(Decompressor** outPtr, const CompressionFlags& flags, const Decompressor::InitArg& initArg, const ResFrameSize* sizes, u64 type) {
    if (type != 6)
        return static_cast<s32>(SizeMismatch);
    
    Decompressor* decompressor = new (initArg.workMemory) Decompressor(
        reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(initArg.workMemory) + sizeof(Decompressor)),
        initArg.workMemorySize - sizeof(Decompressor),
        0x40
    );
    CodecBase* codec = detail::CreateCodec(flags.codec, decompressor->GetAllocator());
    codec->Initialize(initArg.indexStream, initArg.vertexStream, flags._04, decompressor->GetAllocator());
    decompressor->SetCodec(codec);

    u32 streamOffset = sizes->streamOffset.get();
    u32 endOffset = sizes->endOffset.get();
    
    decompressor->SetFPUState(detail::InitFPUState());
    decompressor->SetStreamSizes(streamOffset, endOffset);

    *outPtr = decompressor;

    return streamOffset + endOffset;
}

u32 ConvertResult(u64 raw) {
    if (raw >> 0x1f) {
        if (raw == SizeMismatch)
            return 0x1c;
        else if (raw > 0x80000003)
            return static_cast<u32>(raw) + 0x7ffffffcu;
        else
            return 2;
    } else {
        return 0; // success
    }
}

// decompress function

s32 CreateDecompressor(Decompressor** outPtr, const Decompressor::InitArg& arg, const ResCompressionHeader* res, u64 a4) {
    // nn::util::ReferSymbol("SDK MW+Nintendo+NintendoWare_Meshoptimizer_For_MeshCodec-0_15_0-Release");
    if (a4 != 8)
        return static_cast<s32>(Error20);
    
    CompressionFlags flags{
        res->GetCodecType(),
        static_cast<u32>(res->flags >> 2),
    };
    if (flags.codec != CodecType::Invalid) {
        if (!detail::UnkValueIsValid(flags._04))
            return static_cast<s32>(Error8);
        return CreateDecompressor(outPtr, flags, arg, &res->sizeInfo, 6);
    } else {
        return static_cast<s32>(InvalidCodec);
    }
}

s32 Decompressor::DecompressFrame(const u8* data, size_t size) {
    u32 bitStreamOffset0 = mStreamOffset;
    u32 bitStreamOffset1 = mFrameEndOffset;
    if (bitStreamOffset1 + bitStreamOffset0 != size)
        return SizeMismatch;

    const u8* ptr = reinterpret_cast<const u8*>(data);
    
    // increments ptr
    mStreamOffset = meshopt::decodeVByteReversed(ptr);
    mFrameEndOffset = meshopt::decodeVByteReversed(ptr);

    DecompContext ctx;
    ctx.currentPos = ptr;
    ctx.bitStream0 = BitStreamReader(reinterpret_cast<const u64*>(data + bitStreamOffset0 - 8), BitStreamReader::Direction::Backwards);
    ctx.bitStream1 = BitStreamReader(reinterpret_cast<const u64*>(data + bitStreamOffset0), BitStreamReader::Direction::Forwards);
    ctx.bitStream2 = BitStreamReader(reinterpret_cast<const u64*>(data + bitStreamOffset0 + bitStreamOffset1 - 8), BitStreamReader::Direction::Backwards);

    mCodec->Decompress(ctx);

    if (mFrameEndOffset + mStreamOffset != 0)
        return mFrameEndOffset + mStreamOffset;
    
    detail::SetFPUState(mPreviousFPUState);

    return 0;
}

} // namespace mc