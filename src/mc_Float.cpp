#include "mc_BitStream.h"
#include "mc_Float.h"

#ifdef _MSC_VER
#include <intrin.h>
#elif defined(__GNUC__)
#include <xmmintrin.h>
#endif

namespace mc {

u32 InitFPUState() {
#if defined(__x86_64__) || defined(_M_X64)
    u32 csr = _mm_getcsr();
#else
#if defined(__clang__) || !defined(__GNUC__)  
    u32 csr;
    __asm__("mrs %0, fpcr" : "=r"(csr));
#else
    // only gcc appears to have an intrinsic for this
    u32 csr = __builtin_aarch64_get_fpcr();
#endif
#endif
#if defined(__x86_64__) || defined(_M_X64)
    u32 newCsr = csr & 0xffff9fff; // rounding mode nearest
    newCsr |= 0x8040; // flush denormals (I think nan propagation is always set on x86?)
#elif defined(__aarch64__) || defined(_M_ARM64)
    u32 newCsr = csr & 0xfc3fffff; // rounding mode nearest
    newCsr |= 0x3000000; // nan propagation and flush denormals
#else
    // idk I'm lazy
#endif
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(newCsr);
#else
#if defined(__clang__) || !defined(__GNUC__)
    __asm__("msr fpcr, %0" :: "r"(newCsr));
#else
    __builtin_aarch64_set_fpcr(newCsr);
#endif
#endif
    return csr;
}

void SetFPUState(u32 state) {
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(state);
#else
#if defined(__clang__) || !defined(__GNUC__)
    __asm__("msr fpcr, %0" :: "r"(state));
#else
    __builtin_aarch64_set_fpcr(state);
#endif
#endif
}

template <size_t ComponentCount>
static void WriteHalfFloatDeltas(u16* output, u8** inputStreams, u32 streamCount [[maybe_unused]], const u16* value) {
    static_assert(ComponentCount > 0 && ComponentCount < 5, "Invalid component count");
    
    u8* signBits = inputStreams[0];
    u8* exponentBitsPos = inputStreams[1];
    u8* exponentBitsNeg = inputStreams[2];
    u16* mantissaBits0 = reinterpret_cast<u16*>(inputStreams[3]);
    u16* mantissaBits1 = reinterpret_cast<u16*>(inputStreams[4]);

    for (u32 i = 0; i < ComponentCount; ++i) {
        const u8 sign = *signBits++;
        const u8 exponent = sign ? (*exponentBitsNeg++) : (*exponentBitsPos++);
        const bool cond = exponent + sign == 0;
        const u16 v = cond ? (*mantissaBits0++) : (*mantissaBits1++);
        const u16 mantissa = cond ? (((-(v & 1) ^ v >> 1) + value[i]) & 0x3ff) : v;

        output[i] = ((value[i] + exponent * 0x400) & 0x7c00) | ((value[i] & 0x8000) ^ sign << 0xf) | mantissa;
    }

    inputStreams[0] = signBits;
    inputStreams[1] = exponentBitsPos;
    inputStreams[2] = exponentBitsNeg;
    inputStreams[3] = reinterpret_cast<u8*>(mantissaBits0);
    inputStreams[4] = reinterpret_cast<u8*>(mantissaBits1);
}

template <size_t ComponentCount>
static void WriteFloatDeltas(u32* output, u8** inputStreams, u32 streamCount [[maybe_unused]], const u32* value) {
    static_assert(ComponentCount > 0 && ComponentCount < 5, "Invalid component count");
    
    u8* signBits = inputStreams[0];
    u8* exponentBitsPos = inputStreams[1];
    u8* exponentBitsNeg = inputStreams[2];
    u8* mantissaBits0 = inputStreams[3];
    u8* mantissaBits1 = inputStreams[4];

    for (u32 i = 0; i < ComponentCount; ++i) {
        const u8 sign = *signBits++;
        const u8 exponent = sign ? (*exponentBitsNeg++) : (*exponentBitsPos++);
        const bool cond = exponent + sign == 0;
        u32 v;
        if (cond) {
            v = Swap(*reinterpret_cast<u32*>(mantissaBits0));
            mantissaBits0 += 3;
        } else {
            v = Swap(*reinterpret_cast<u32*>(mantissaBits1));
            mantissaBits1 += 3;
        }
        const u32 mantissa = cond ? (((-(v >> 8 & 1) ^ v >> 9) + value[i]) & 0x7fffff) : (v >> 8);

        output[i] = ((value[i] + exponent * 0x800000) & 0x7f800000) | ((value[i] & 0x80000000) ^ sign << 0x1f) | mantissa;
    }

    inputStreams[0] = signBits;
    inputStreams[1] = exponentBitsPos;
    inputStreams[2] = exponentBitsNeg;
    inputStreams[3] = mantissaBits0;
    inputStreams[4] = mantissaBits1;
}

void WriteDeltas(u32* output, u8** inputStreams, u32 streamCount, const Vec2f& value) {
    WriteFloatDeltas<2>(output, inputStreams, streamCount, value.raw);
}

void WriteDeltas(u16* output, u8** inputStreams, u32 streamCount, const Vec2h& value) {
    WriteHalfFloatDeltas<2>(output, inputStreams, streamCount, value.raw);
}

void WriteDeltas(u32* output, u8** inputStreams, u32 streamCount, const Vec3f& value) {
    WriteFloatDeltas<3>(output, inputStreams, streamCount, value.raw);
}

void WriteDeltas(u16* output, u8** inputStreams, u32 streamCount, const Vec3h& value) {
    WriteHalfFloatDeltas<3>(output, inputStreams, streamCount, value.raw);
}

} // namespace mc