#include "mc_Codec.h"
#include "mc_Float.h"
#include "mc_IndexCodec.h"
#include "mc_MeshCodec.h"
#include "mc_StackAllocator.h"
#include "mc_Zstd.h"

#include <memory>

namespace mc {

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

namespace detail {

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

// nn::util::BinaryFileHeader
struct BinaryFileHeader {
    u64 magic;
    u8 verMicro;
    u8 verMinor;
    u16 verMajor;
    u16 bom;
    u8 align;
    u32 filenameOffset;
    u16 isRelocated;
    u16 firstBlockOffset;
    u32 relocationTableOffset;
    u32 fileSize;
};

static void* AlignedAllocate(std::size_t size, std::size_t align) {
#if defined(WIN32)
    return _aligned_malloc(size, align);
#else
    return std::aligned_alloc(align, size);
#endif
}

struct DeleteAligned {
    template <typename T>
    void operator()(T* ptr) {
#if defined(WIN32)
        _aligned_free(ptr);
#else
        std::free(ptr);
#endif
    }
};

template <typename T>
using aligned_unique_ptr = std::unique_ptr<T, DeleteAligned>;

static aligned_unique_ptr<void> AllocateAligned(std::size_t size, std::size_t align) {
    return aligned_unique_ptr<void>(AlignedAllocate(size, align));
}

// lazy hack
static inline bool HasFMSHSection(const void* ptr) {
    return (*(reinterpret_cast<const u8*>(ptr) + 0xee) >> 3) & 1;
}

size_t GetFrameSize(const ResCompressionHeader* header) {
    return header->sizeInfo.streamOffset.get() + header->sizeInfo.endOffset.get();
}

u32 DecompressFMSH(void* dst, size_t dstSize [[maybe_unused]], const void* src, size_t srcSize, void* workBuffer) {
    const ResMeshCodecHeader* header = reinterpret_cast<const ResMeshCodecHeader*>(src);

    StreamContext indexContext{
        .stream = reinterpret_cast<u8*>(dst),
        .size = header->indexOutputSize,
        .alignment = header->indexAlign,
    };
    StreamContext vertexContext{
        .stream = reinterpret_cast<u8*>((reinterpret_cast<uintptr_t>(dst) + header->vertexAlign + indexContext.size - 1) & -header->vertexAlign),
        .size = header->vertexOutputSize,
        .alignment = header->vertexAlign,
    };
    
    Decompressor::InitArg initArg{
        .indexStream = &indexContext,
        .vertexStream = &vertexContext,
        .workMemory = workBuffer,
        .workMemorySize = header->workMemSize,
    };

    Decompressor* allocator;
    s32 result = CreateDecompressor(&allocator, initArg, &header->compHeader, 8);
    s32 blockSize = result;

    if (result > -1) {
        u32 offset = 0x22;
        const u8* pos = reinterpret_cast<u8*>(reinterpret_cast<uintptr_t>(src) + 0x22);
        
        while (result > -1) {
            if (blockSize == 0) {
                return offset != srcSize ? 0x1c : 0;
            }
            
            offset += blockSize;
            result = allocator->DecompressFrame(pos, blockSize);
            pos += blockSize;
            blockSize = result;
        }
    }

    return ConvertResult(static_cast<u64>(result));
}

bool DecompressMC(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer, size_t workBufferSize) {
    if (srcSize < 0xc || src == nullptr)
        return false;

    auto header = reinterpret_cast<const ResMeshCodecPackageHeader*>(src);

    if (header->magic != ResMeshCodecPackageHeader::cMagic)
        return false;

    if (header->versionMajor != 0 || header->versionMinor > 1)
        return false;

    const size_t decompressedSize = header->GetDecompressedSize();

    if (dstSize < decompressedSize)
        return false;

    ZSTD_DCtx* dctx = ZSTD_createDCtx();
    ZSTD_DCtx_setParameter(dctx, ZSTD_d_experimentalParam1, 1);
    ZSTD_decompressBegin(dctx);
    size_t size = 1;
    size_t result = 0;
    size_t remaining = srcSize - sizeof(ResMeshCodecPackageHeader);
    size_t remainingOutput = decompressedSize;
    const u8* ptr = reinterpret_cast<const u8*>(src) + sizeof(ResMeshCodecPackageHeader);
    u8* output = reinterpret_cast<u8*>(dst);
    do {
        result = ZSTD_decompressContinue(dctx, output, remainingOutput, ptr, size);
        if (ZSTD_isError(result))
            return false;
        ptr += size;
        remaining -= size;
        size = ZSTD_nextSrcSizeToDecompress(dctx);
        output += result;
        remainingOutput -= result;
    } while (size != 0);
    ZSTD_freeDCtx(dctx);

    if (!HasFMSHSection(dst))
        return true;

    auto fileHeader = reinterpret_cast<const BinaryFileHeader*>(dst);

    auto fmshHeader = reinterpret_cast<const ResMeshCodecHeader*>(AlignUp(ptr, 4));

    if (fmshHeader->magic != ResMeshCodecHeader::cMagic)
        return false;
    
    // for whatever reason, with some files, ZSTD_decompressContinue writes way past the end of the buffer (even though it returns the correct size)
    // unsure if this is because Nintendo made changes to the zstd implementation, but we can fix this with a hack by memsetting everything
    // past the end of the bfres file data to 0 - the game itself doesn't do this but it appears to work fine
    // it might also be ZSTD versions (totk uses 1.3.7 or something) but that version doesn't have ZSTD_DCtx's definition in a header file
    // so it'd require some edits to use
    std::memset(reinterpret_cast<u8*>(dst) + fileHeader->fileSize, 0, dstSize - fileHeader->fileSize);
    
    const u32 align = std::max(fmshHeader->vertexAlign, fmshHeader->indexAlign);
    output = AlignUp(AlignUp(reinterpret_cast<u8*>(dst) + fileHeader->fileSize, 8) + 0x120, align);
    u32* sizeHeader = reinterpret_cast<u32*>(AlignUp(reinterpret_cast<u8*>(dst) + fileHeader->fileSize, 8));
    sizeHeader[0] = reinterpret_cast<uintptr_t>(output) - reinterpret_cast<uintptr_t>(dst);
    sizeHeader[1] = decompressedSize;

    const size_t compressedSize = remaining - static_cast<size_t>(reinterpret_cast<const u8*>(fmshHeader) - ptr);
    if (workBuffer) {
        if (workBufferSize < fmshHeader->workMemSize)
            return false;
        
        if (DecompressFMSH(output, fmshHeader->vertexOutputSize + fmshHeader->indexOutputSize, fmshHeader, compressedSize, workBuffer)) // 0 == success
            return false;
    } else {
        auto work = AllocateAligned(fmshHeader->workMemSize, alignof(StackAllocator));

        if (DecompressFMSH(output, fmshHeader->vertexOutputSize + fmshHeader->indexOutputSize, fmshHeader, compressedSize, work.get())) // 0 == success
            return false;
    }

    return true;
}

bool DecompressChunk(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer, size_t workBufferSize) {
    if (srcSize < 0x1c)
        return false;
    
    auto header = reinterpret_cast<const ResChunkHeader*>(src);

    const size_t decompressedSize = header->decompressedSize;

    if (dstSize < decompressedSize)
        return false;
    
    auto work = aligned_unique_ptr<void>();
    if (workBuffer) {
        if (workBufferSize < header->workMemSize)
            return false;
    } else {
        work = AllocateAligned(header->workMemSize, alignof(StackAllocator));
        workBuffer = work.get();
    }

    StreamContext indexContext{
        .stream = reinterpret_cast<u8*>(dst) + header->vertexOutputSize,
        .size = header->indexOutputSize,
        .alignment = 2,
    };

    StreamContext vertexContext{
        .stream = reinterpret_cast<u8*>(dst),
        .size = header->vertexOutputSize,
        .alignment = 4,
    };

    Decompressor::InitArg initArg{
        .indexStream = &indexContext,
        .vertexStream = &vertexContext,
        .workMemory = workBuffer,
        .workMemorySize = header->workMemSize,
    };

    Decompressor* decompressor;
    s32 result = CreateDecompressor(&decompressor, initArg, &header->compHeader, 8);
    s32 blockSize = result;

    if (result > -1) {
        u32 offset = 0x1c;
        const u8* pos = reinterpret_cast<u8*>(reinterpret_cast<uintptr_t>(src) + 0x1c);
        
        while (result > -1) {
            if (blockSize == 0) {
                return offset == srcSize;
            }
            
            offset += blockSize;
            result = decompressor->DecompressFrame(pos, blockSize);
            pos += blockSize;
            blockSize = result;
        }
    }

    return ConvertResult(static_cast<u64>(result)) == 0;
}

std::size_t GetQuadDecompressedSize(const void* src, size_t srcSize) {
    if (srcSize < 0x4) {
        return 0;
    }

    const auto decompressedSize = ZSTD_getFrameContentSize(reinterpret_cast<const std::uint8_t*>(src) + 4, srcSize - 4);
    if (decompressedSize == ZSTD_CONTENTSIZE_UNKNOWN || decompressedSize == ZSTD_CONTENTSIZE_ERROR) {
        return 0;
    }

    return decompressedSize;
}

bool DecompressQuad(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer, size_t workBufferSize) {
    if (srcSize < 0x4)
        return false;
    
    // first 4 bytes is the crbin id
    const void* frameHeader = reinterpret_cast<const void*>(reinterpret_cast<uintptr_t>(src) + 4);

    auto work = aligned_unique_ptr<void>();
    if (workBuffer) {
        if (workBufferSize < sizeof(ZSTD_DCtx))
            return false;
    } else {
        work = AllocateAligned(sizeof(ZSTD_DCtx), alignof(ZSTD_DCtx));
        workBuffer = work.get();
        workBufferSize = sizeof(ZSTD_DCtx);
    }

    const size_t decompressedSize = ZSTD_getFrameContentSize(frameHeader, srcSize - 4);

    if (dstSize < decompressedSize)
        return false;

    ZSTD_DCtx* dctx = ZSTD_initStaticDCtx(workBuffer, workBufferSize);
    const size_t result = ZSTD_decompressDCtx(dctx, dst, dstSize, frameHeader, srcSize - 4);

    return !ZSTD_isError(result);
}

} // namespace mc