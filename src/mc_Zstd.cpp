#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4996)
#elif defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

#include "mc_MeshOptimizer.h"
#include "mc_Zstd.h"

namespace mc {

void InitializeZstdDCtx(ZSTD_DCtx** out, void* wksp, size_t wkspSize) {
    // I think there's a bug in the original code where they hardcode this instead of forwarding the wkspSize parameter
    ZSTD_DCtx* dctx = ZSTD_initStaticDCtx(wksp, wkspSize);
    ZSTD_decompressBegin(dctx);
    *out = dctx;
}

void DecompressBlock(ZSTD_DCtx* dctx, void* dst, size_t dstSize, const void* src, size_t srcSize, u32 notCompressed) {
    if (notCompressed != 0) {
        ZSTD_memcpy(dst, src, srcSize & 0xffffffff);
        ZSTD_insertBlock(dctx, dst, srcSize & 0xffffffff);
    } else {
        ZSTD_decompressBlock(dctx, dst, dstSize & 0xffffffff, src, srcSize & 0xffffffff);
    }
}

u32 ProcessBlock(ZSTD_DCtx* dctx, void* dst, size_t dstSize, const void* src, size_t srcSize, u32 notCompressed) {
    if (notCompressed != 0) {
        ZSTD_memcpy(dst, src, srcSize & 0xffffffff);
        return ZSTD_insertBlock(dctx, dst, srcSize & 0xffffffff);
    } else {
        return ZSTD_decompressBlock(dctx, dst, dstSize & 0xffffffff, src, srcSize & 0xffffffff);
    }
}

void DecompressVertexStream(ZSTD_DCtx* dctx, void* dst, s32 dstSize, DecompContext* ctx, s32 maxBlockSize) {
    u32 isNotCompressed = ctx->bitStream0.ReadBackwards(1);
    s32 dstCapacity = dstSize;

    if (dstSize > maxBlockSize) {
        while (dstCapacity > maxBlockSize) {
            if (isNotCompressed) {
                ZSTD_memcpy(dst, ctx->currentPos, maxBlockSize);
                ZSTD_insertBlock(dctx, dst, maxBlockSize);
                ctx->currentPos += maxBlockSize;
                dstCapacity -= maxBlockSize;
                dst = reinterpret_cast<u8*>(dst) + maxBlockSize;
            } else {
                u32 blockSize = meshopt::decodeVByte(ctx->currentPos);
                ZSTD_decompressBlock(dctx, dst, maxBlockSize, ctx->currentPos, blockSize);
                ctx->currentPos += blockSize;
                dstCapacity -= maxBlockSize;
                dst = reinterpret_cast<u8*>(dst) + maxBlockSize;
            }
            isNotCompressed = ctx->bitStream0.ReadBackwards(1);
        }
    }

    if (isNotCompressed) {
        ZSTD_memcpy(dst, ctx->currentPos, dstCapacity);
        ZSTD_insertBlock(dctx, dst, dstCapacity);
        ctx->currentPos += dstCapacity;
    } else {
        u32 blockSize = meshopt::decodeVByte(ctx->currentPos);
        ZSTD_decompressBlock(dctx, dst, dstCapacity, ctx->currentPos, blockSize);
        ctx->currentPos += blockSize;
    }
}

void InsertUncompressedBlock(ZSTD_DCtx* dctx, void* dst, s32 size) {
    if (size)
        ZSTD_insertBlock(dctx, dst, static_cast<size_t>(size));

    ZSTD_memcpy(dctx->entropy.rep, repStartValue, sizeof(repStartValue));
}

void InsertBlocks(ZSTD_DCtx* dctx, void* buf1, s32 bufSize1, void* buf2, s32 bufSize2) {
    if (bufSize1)
        ZSTD_insertBlock(dctx, buf1, static_cast<size_t>(bufSize1));

    if (bufSize2)
        ZSTD_insertBlock(dctx, buf2, static_cast<size_t>(bufSize2));

    ZSTD_memcpy(dctx->entropy.rep, repStartValue, sizeof(repStartValue));
}

} // namespace mc

#ifdef _MSC_VER
#pragma warning(pop)
#elif defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif