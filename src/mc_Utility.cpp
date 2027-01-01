#include "mc_Codec.h"
#include "mc_Decompression.h"
#include "mc_MeshCodec.h"
#include "mc_MeshDecompression.h"
#include "mc_StackAllocator.h"
#include "mc_Zstd.h"

#include <cstring>
#include <memory>

namespace mc {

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

struct ResMeshCodecPackageHeader {
    u32 magic; // MCPK
    u8 versionMicro;
    u8 versionMinor;
    u16 versionMajor;
    u32 flags;

    u32 GetDecompressedSize() const {
        return (flags >> 5) << (flags & 0xf);
    }

    static constexpr u32 cMagic = 0x4b50434d;
};

struct ResChunkHeader {
    u32 chunkHash;
    u32 vertexOutputSize;
    u32 indexOutputSize;
    u32 decompressedSize;
    u32 workMemSize;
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
    return (*(static_cast<const u8*>(ptr) + 0xee) >> 3) & 1;
}

size_t GetMeshCodecPackageDecompressedSize(const void* src, size_t srcSize) {
    if (srcSize < sizeof(ResMeshCodecPackageHeader)) {
        return 0;
    }

    return static_cast<const ResMeshCodecPackageHeader*>(src)->GetDecompressedSize();
}

bool DecompressMeshCodecPackage(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer, size_t workBufferSize) {
    if (srcSize < 0xc || src == nullptr) {
        return false;
    }

    auto header = static_cast<const ResMeshCodecPackageHeader*>(src);

    if (header->magic != ResMeshCodecPackageHeader::cMagic) {
        return false;
    }

    if (header->versionMajor != 0 || header->versionMinor > 1) {
        return false;
    }

    const size_t decompressedSize = header->GetDecompressedSize();

    if (dstSize < decompressedSize) {
        return false;
    }

    auto work = aligned_unique_ptr<void>();
    if (workBuffer) {
        if (workBufferSize < sizeof(ZSTD_DCtx)) {
            return false;
        }
    } else {
        work = AllocateAligned(sizeof(ZSTD_DCtx), alignof(ZSTD_DCtx));
        workBuffer = work.get();
        workBufferSize = sizeof(ZSTD_DCtx);
    }

    ZSTD_DCtx* dctx = ZSTD_initStaticDCtx(workBuffer, workBufferSize);
    ZSTD_DCtx_setParameter(dctx, ZSTD_d_experimentalParam1, 1);
    ZSTD_decompressBegin(dctx);
    size_t size = 1;
    size_t result = 0;
    size_t remaining = srcSize - sizeof(ResMeshCodecPackageHeader);
    size_t remainingOutput = decompressedSize;
    const u8* ptr = static_cast<const u8*>(src) + sizeof(ResMeshCodecPackageHeader);
    u8* output = static_cast<u8*>(dst);
    do {
        result = ZSTD_decompressContinue(dctx, output, remainingOutput, ptr, size);
        if (ZSTD_isError(result)) {
            return false;
        }
        ptr += size;
        remaining -= size;
        size = ZSTD_nextSrcSizeToDecompress(dctx);
        output += result;
        remainingOutput -= result;
    } while (size != 0);

    if (!HasFMSHSection(dst)) {
        return true;
    }

    auto fileHeader = static_cast<const BinaryFileHeader*>(dst);

    auto fmshHeader = reinterpret_cast<const ResMeshHeader*>(AlignUp(ptr, 4));

    if (fmshHeader->magic != ResMeshHeader::cMagic) {
        return false;
    }
    
    // for whatever reason, with some files, ZSTD_decompressContinue writes way past the end of the buffer (even though it returns the correct size)
    // unsure if this is because Nintendo made changes to the zstd implementation, but we can fix this with a hack by memsetting everything
    // past the end of the bfres file data to 0 - the game itself doesn't do this but it appears to work fine
    // it might also be ZSTD versions (totk uses 1.3.7 or something) but that version doesn't have ZSTD_DCtx's definition in a header file
    // so it'd require some edits to use
    std::memset(static_cast<u8*>(dst) + fileHeader->fileSize, 0, dstSize - fileHeader->fileSize);
    
    const u32 align = std::max(fmshHeader->vertexAlign, fmshHeader->indexAlign);
    output = AlignUp(AlignUp(static_cast<u8*>(dst) + fileHeader->fileSize, 8) + 0x120, align);
    u32* sizeHeader = reinterpret_cast<u32*>(AlignUp(static_cast<u8*>(dst) + fileHeader->fileSize, 8));
    sizeHeader[0] = reinterpret_cast<uintptr_t>(output) - reinterpret_cast<uintptr_t>(dst);
    sizeHeader[1] = decompressedSize;

    if (workBufferSize < fmshHeader->workMemSize) {
        if (work == nullptr) { // user-provided work buffer, don't realloc
            return false;
        }

        work = AllocateAligned(fmshHeader->workMemSize, alignof(StackAllocator));
        workBuffer = work.get();
    }

    const size_t compressedSize = remaining - static_cast<size_t>(reinterpret_cast<const u8*>(fmshHeader) - ptr);
    return DecompressMesh(output, fmshHeader->vertexOutputSize + fmshHeader->indexOutputSize, fmshHeader, compressedSize, workBuffer) == 0;
}

size_t GetChunkDecompressedSize(const void* src, size_t srcSize) {
    if (srcSize < sizeof(ResChunkHeader)) {
        return 0;
    }

    return static_cast<const ResChunkHeader*>(src)->decompressedSize;
}

bool DecompressChunk(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer, size_t workBufferSize) {
    if (srcSize < sizeof(ResChunkHeader)) {
        return false;
    }
    
    auto header = static_cast<const ResChunkHeader*>(src);

    const size_t decompressedSize = header->decompressedSize;

    if (dstSize < decompressedSize) {
        return false;
    }
    
    auto work = aligned_unique_ptr<void>();
    if (workBuffer) {
        if (workBufferSize < header->workMemSize) {
            return false;
        }
    } else {
        work = AllocateAligned(header->workMemSize, alignof(StackAllocator));
        workBuffer = work.get();
    }

    StreamContext indexContext{
        .stream = static_cast<u8*>(dst) + header->vertexOutputSize,
        .size = header->indexOutputSize,
        .alignment = 2,
    };

    StreamContext vertexContext{
        .stream = static_cast<u8*>(dst),
        .size = header->vertexOutputSize,
        .alignment = 4,
    };

    Decompressor::InitArg initArg{
        .indexStream = &indexContext,
        .vertexStream = &vertexContext,
        .workMemory = workBuffer,
        .workMemorySize = header->workMemSize,
    };

    return Decompress(initArg, header + 1, srcSize - sizeof(ResChunkHeader)) == 0;
}

std::size_t GetQuadDecompressedSize(const void* src, size_t srcSize) {
    if (srcSize < sizeof(u32)) {
        return 0;
    }

    const auto decompressedSize = ZSTD_getFrameContentSize(static_cast<const u8*>(src) + 4, srcSize - 4);
    if (decompressedSize == ZSTD_CONTENTSIZE_UNKNOWN || decompressedSize == ZSTD_CONTENTSIZE_ERROR) {
        return 0;
    }

    return decompressedSize;
}

bool DecompressQuad(void* dst, size_t dstSize, const void* src, size_t srcSize, void* workBuffer, size_t workBufferSize) {
    if (srcSize < sizeof(u32)) {
        return false;
    }
    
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
    ZSTD_freeDCtx(dctx);

    return !ZSTD_isError(result);
}

} // namespace mc