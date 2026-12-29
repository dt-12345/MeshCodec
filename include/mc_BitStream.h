#pragma once

#include "mc_Types.h"

#ifdef _MSC_VER
#include <stdlib.h>
#include <immintrin.h>
#include <intrin.h>
#elif defined(__APPLE__)
#include <libkern/OSByteOrder.h>
#elif defined(__linux__)
#include <byteswap.h>
#endif

namespace mc {

inline u64 Swap(u64 value) {
#ifdef _MSC_VER
    return _byteswap_uint64(value);
#elif defined(__APPLE__)
    return OSSwapInt64(value);
#elif defined(__linux__)
    return bswap_64(value);
#elif defined(__GNUC__) // covers both gcc and clang
    return __builtin_bswap64(value);
#else
    return ((value & 0xff00000000000000u) >> 56u) |
            ((value & 0x00ff000000000000u) >> 40u) |
            ((value & 0x0000ff0000000000u) >> 24u) |
            ((value & 0x000000ff00000000u) >>  8u) |
            ((value & 0x00000000ff000000u) <<  8u) |      
            ((value & 0x0000000000ff0000u) << 24u) |
            ((value & 0x000000000000ff00u) << 40u) |
            ((value & 0x00000000000000ffu) << 56u);
#endif
}

inline u32 Swap(u32 value) {
    #ifdef _MSC_VER
        return _byteswap_ulong(value);
    #elif defined(__APPLE__)
        return OSSwapInt32(value);
    #elif defined(__linux__)
        return bswap_32(value);
    #elif defined(__GNUC__) // covers both gcc and clang
        return __builtin_bswap32(value);
    #else
        value = (value & 0x0000ffffu) << 16 | (value & 0xffff0000) >> 16;
        return (value & 0x00ff00ff) << 8 | (value & 0xff00ff00) >> 8;
    #endif
    }

inline u32 Clz(u64 value) {
#if defined(__x86_64__) || defined(_M_X64)
    // bsr on x86 has undefined behavior when the operand is 0, clz on aarch64 returns 0x20
    if (value == 0) return 0x20;
#endif
#ifdef _MSC_VER
    return _lzcnt_u64(value);
#elif defined(__GNUC__)
    return __builtin_clzll(value);
#endif
}

inline u32 Clz(u32 value) {
#if defined(__x86_64__) || defined(_M_X64)
    if (value == 0) return 0x20;
#endif
#ifdef _MSC_VER
    return _lzcnt_u32(value);
#elif defined(__GNUC__)
    return __builtin_clz(value);
#endif
}

inline u32 Popcount(u32 value) {
#ifdef _MSC_VER
    return __popcnt(value);
#elif defined(__GNUC__)
    return  __builtin_popcount(value);
#else
    value -= (value >> 1 & 0x55555555);
    value = (value & 0x33333333) + (value >> 2 & 0x33333333);
    return (value + (value >> 4) & 0x0F0F0F0F) * 0x01010101 >> 0x18;
#endif
}

struct CompositeBitOffsetContext {
    u32 offset0;
    u32 offset1;
    u32 offset2;
};

struct CompositeBitRemainderContext {
    u64 value0;
    u64 value1;
    u64 value2;
};

// no bounds checking so be careful
// stream should be at least 64 bits long
class BitStreamReader {
public:
    enum class Direction : s32 {
        Backwards = -1,
        Forwards = 1,
    };

    BitStreamReader() = default;
    explicit BitStreamReader(const u64* stream, Direction dir = Direction::Backwards) : mStream(stream), mDirection(dir) {}

    // Read nbits from the stream in the specified direction and advance the stream
    u64 Read(u32 nbits, Direction dir) {
        // assume we read at least one bit
        const u64 value = GetCurrentValue(dir);
        Advance(value, nbits, dir);
        return value >> (0x40 - nbits);
    }

    // Read nbits from the stream in the reader's direction and advance the stream
    u64 Read(u32 nbits) {
        return Read(nbits, mDirection);
    }

    // Read current u64 value from stream in the specified direction and advance only the stream position
    u64 Read(Direction dir) {
        const u64 value = ReadImpl(dir);
        AdvanceStreamPos(dir);
        return value;
    }

    // Read current u64 value from stream in the reader's direction and advance only the stream position
    u64 Read() {
        const u64 value = ReadImpl(mDirection);
        AdvanceStreamPos(mDirection);
        return value;
    }

    // Read nbits from the stream in the backwards direction and advance the stream
    u64 ReadBackwards(u32 nbits) {
        return Read(nbits, Direction::Backwards);
    }

    // Read nbits from the stream in the forwards direction and advance the stream
    u64 ReadForwards(u32 nbits) {
        return Read(nbits, Direction::Forwards);
    }

    // Read current u64 value from stream in the backwards direction and advance only the stream position
    u64 ReadBackwards() {
        return Read(Direction::Backwards);
    }

    // Read current u64 value from stream in the forwards direction and advance only the stream position
    u64 ReadForwards() {
        return Read(Direction::Forwards);
    }

    // Read until the first non-zero bit in the specified direction and advance the stream
    // Note: consumes the non-zero bit and returns the number of zeros
    u64 ReadZeros(Direction dir) {
        const u64 value = GetCurrentValue(dir);;
        const u32 numZeros = Clz(value);
        Advance(value, numZeros + 1, dir);
        return numZeros;
    }

    // Read until the first non-zero bit in the reader's direction and advance the stream
    // Note: consumes the non-zero bit and returns the number of zeros
    u64 ReadZeros() {
        return ReadZeros(mDirection);
    }

    // Read until the first non-zero bit in the backwards direction and advance the stream
    // Note: consumes the non-zero bit and returns the number of zeros
    u64 ReadZerosBackwards() {
        return ReadZeros(Direction::Backwards);
    }

    // Read until the first non-zero bit in the forwards direction and advance the stream
    // Note: consumes the non-zero bit and returns the number of zeros
    u64 ReadZerosForwards() {
        return ReadZeros(Direction::Forwards);
    }

    void AdvanceStreamValue(u64 value, u32 nbits) {
        // mOffset | 0x38 is equivalent to 0x38 + mOffset % 8 if mOffset < 64
        // 0x38 preserves the minimum 1 byte overlap between the remainder and newly read value
        // we add mOffset % 8 because those bits are covered by the remainder
        // then subtract nbits because those bits are not covered by the remainder
        mOffset = (mOffset | 0x38u) - nbits;
        mRemainder = value << nbits;
    }

    void SetBitOffset(u32 offset) {
        mOffset = offset;
    }

    void SetRemainder(u64 remainder) {
        mRemainder = remainder;
    }

    u32 GetBitOffset() const {
        return mOffset;
    }

    u64 GetRemainder() const {
        return mRemainder;
    }

protected:
    u64 ReadImpl(Direction dir) const {
        const u64 raw = *mStream;
        if (dir == Direction::Forwards) {
            return Swap(raw) >> mOffset;
        } else {
            return raw >> mOffset;
        }
    }

    u64 GetCurrentValue(Direction dir) const {
        return ReadImpl(dir) | mRemainder;
    }

    void AdvanceStreamPos(Direction dir) {
        mStream = reinterpret_cast<u64*>(reinterpret_cast<uintptr_t>(mStream) + CalcMoveOffset(dir));
    }

    void Advance(u64 value, u32 nbits, Direction dir) {
        AdvanceStreamPos(dir);
        AdvanceStreamValue(value, nbits);
    }

    s64 CalcMoveOffset(Direction dir) const {
        // 8 - mOffset / 8 - 1
        // we shift over by the maximum allowable amount based on what we read
        // mOffset / 8 tells us how many full bytes were captured in this read by *mStream >> mOffset
        // 8 - mOffset / 8 is the max number of bytes we could advance by
        // we subtract 1 from this we need to preserve at least one byte to overlap the remainder properly
        // => if we were to shift a full 8, then the remainder and newly read value would clash
        if (dir == Direction::Forwards) {
            return static_cast<s32>(mOffset >> 3 ^ 7);
        } else {
            return -static_cast<s32>(mOffset >> 3 ^ 7);
        }
    }

    const u64* mStream      = nullptr;
    u64 mRemainder          = 0;
    u32 mOffset             = 0;
    Direction mDirection    = Direction::Backwards;
};

} // namespace mc