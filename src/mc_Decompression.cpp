#include "mc_Codec.h"
#include "mc_CompressionFormat.h"
#include "mc_DecompContext.h"
#include "mc_Decompression.h"
#include "mc_Float.h"
#include "mc_MeshOptimizer.h"
#include "mc_Unknown.h"

namespace mc {

namespace detail {

struct CompressionFlags {
    CodecType codec;
    u32 _04;
};

u32 CreateDecompressor(Decompressor** outPtr, const CompressionFlags& flags, const Decompressor::InitArg& initArg, const void* data, size_t size) {
    if (size != sizeof(ResFrameSize)) {
        return SizeMismatch;
    }
    
    const auto sizes = static_cast<const ResFrameSize*>(data);

    Decompressor* decompressor = new (initArg.workMemory) Decompressor(
        reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(initArg.workMemory) + sizeof(Decompressor)),
        initArg.workMemorySize - sizeof(Decompressor),
        0x40
    );
    CodecBase* codec = CreateCodec(flags.codec, decompressor->GetAllocator());
    codec->Initialize(initArg.indexStream, initArg.vertexStream, flags._04, decompressor->GetAllocator());
    decompressor->SetCodec(codec);

    u32 streamOffset = sizes->streamOffset.get();
    u32 endOffset = sizes->endOffset.get();
    
    decompressor->SetFPUState(InitFPUState());
    decompressor->SetStreamSizes(streamOffset, endOffset);

    *outPtr = decompressor;

    return streamOffset + endOffset;
}

static bool IsError(u32 result) {
    return static_cast<s32>(result) < 0;
}

u32 ConvertResult(u32 raw) {
    if (!IsError(raw)) {
        return 0; // success
    }

    if (raw == SizeMismatch) {
        return 0x1c;
    } else if (raw > 0x80000003) {
        return raw + 0x7ffffffc;
    } else {
        return 2;
    }
}

} // namespace detail

u32 Decompress(const Decompressor::InitArg& arg, const void* data, size_t size) {
    if (size == 0) {
        return 0;
    }

    if (size < sizeof(ResCompressionHeader)) {
        return 0x1c;
    }

    // nn::util::ReferSymbol("SDK MW+Nintendo+NintendoWare_Meshoptimizer_For_MeshCodec-0_15_0-Release");

    const auto header = static_cast<const ResCompressionHeader*>(data);
    const detail::CompressionFlags flags = {
        .codec = header->GetCodecType(),
        ._04 = static_cast<u32>(header->flags >> 2),
    };

    if (flags.codec == CodecType::Invalid) {
        return InvalidCodec;
    }

    if (!UnkValueIsValid(flags._04)) {
        return Error8;
    }

    Decompressor* decompressor;
    u32 res = detail::CreateDecompressor(&decompressor, flags, arg, &header->sizeInfo, sizeof(header->sizeInfo));
    
    auto pos = static_cast<const u8*>(data) + sizeof(ResCompressionHeader);
    while (!detail::IsError(res)) {
        const u32 size = res;
        if (size == 0) {
            return 0;
        }

        res = decompressor->DecompressFrame(pos, size);
        pos += size;
    }

    return detail::ConvertResult(res);
}

u32 CreateDecompressor(Decompressor** outPtr, const Decompressor::InitArg& arg, const void* data, size_t size) {
    // nn::util::ReferSymbol("SDK MW+Nintendo+NintendoWare_Meshoptimizer_For_MeshCodec-0_15_0-Release");
    if (size != sizeof(ResCompressionHeader)) {
        return Error20;
    }
    
    const auto header = static_cast<const ResCompressionHeader*>(data);
    const detail::CompressionFlags flags = {
        .codec = header->GetCodecType(),
        ._04 = static_cast<u32>(header->flags >> 2),
    };

    if (flags.codec == CodecType::Invalid) {
        return InvalidCodec;
    }

    if (!UnkValueIsValid(flags._04)) {
        return Error8;
    }

    return detail::CreateDecompressor(outPtr, flags, arg, &header->sizeInfo, sizeof(header->sizeInfo));
}

s32 Decompressor::DecompressFrame(const void* data, size_t size) {
    u32 bitStreamOffset0 = mStreamOffset;
    u32 bitStreamOffset1 = mFrameEndOffset;
    if (bitStreamOffset1 + bitStreamOffset0 != size) {
        return SizeMismatch;
    }

    const u8* data8 = static_cast<const u8*>(data);
    const u8* ptr = data8;
    
    // increments ptr
    mStreamOffset = meshopt::decodeVByteReversed(ptr);
    mFrameEndOffset = meshopt::decodeVByteReversed(ptr);

    DecompContext ctx;
    ctx.currentPos = ptr;
    ctx.bitStream0 = BitStreamReader(reinterpret_cast<const u64*>(data8 + bitStreamOffset0 - 8), BitStreamReader::Direction::Backwards);
    ctx.bitStream1 = BitStreamReader(reinterpret_cast<const u64*>(data8 + bitStreamOffset0), BitStreamReader::Direction::Forwards);
    ctx.bitStream2 = BitStreamReader(reinterpret_cast<const u64*>(data8 + bitStreamOffset0 + bitStreamOffset1 - 8), BitStreamReader::Direction::Backwards);

    mCodec->Decompress(ctx);

    if (mFrameEndOffset + mStreamOffset != 0) {
        return mFrameEndOffset + mStreamOffset;
    }
    
    SetFPUState(mPreviousFPUState);

    return 0;
}

} // namespace mc