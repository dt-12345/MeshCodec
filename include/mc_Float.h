#pragma once

#include "mc_Types.h"

#include <cmath>
#include <limits>

#ifdef _MSC_VER
#include <cstring>
#endif

namespace mc {

u32 InitFPUState();

void SetFPUState(u32 state);

// does msvc really not have 16 bit float support...
// whatever
#ifdef _MSC_VER
template <typename T, size_t N>
struct fTxN {
    T values[N];

    constexpr fTxN() noexcept = default;

    constexpr fTxN(T x, T y) noexcept requires (N == 2)  {
        values[0] = x; values[1] = y;
    }

    constexpr fTxN(T x, T y, T z) noexcept requires (N == 3) {
        values[0] = x; values[1] = y; values[2] = z;
    }

    constexpr fTxN(T x, T y, T z, T w) noexcept requires (N == 4) {
        values[0] = x; values[1] = y; values[2] = z; values[3] = 4;
    }

    constexpr fTxN operator=(const fTxN& other) noexcept {
        std::memcpy(&this->values, &other.values, sizeof(fTxN));
        return *this;
    }

    constexpr fTxN operator+(const fTxN& other) const noexcept requires requires (T a, T b) {
        { a + b } -> std::same_as<T>;
    } {
        fTxN res;
        for (size_t i = 0; i < N; ++i) {
            res.values[i] = this->values[i] + other.values[i];
        }
        return res;
    }

    constexpr fTxN operator-(const fTxN& other) const noexcept requires requires (T a, T b) {
        { a - b } -> std::same_as<T>;
    } {
        fTxN res;
        for (size_t i = 0; i < N; ++i) {
            res.values[i] = this->values[i] - other.values[i];
        }
        return res;
    }

    constexpr fTxN operator*(const fTxN& other) const noexcept requires requires (T a, T b) {
        { a * b } -> std::same_as<T>;
    } {
        fTxN res;
        for (size_t i = 0; i < N; ++i) {
            res.values[i] = this->values[i] * other.values[i];
        }
        return res;
    }
};

using f16x2 = fTxN<f16, 2>;
using f16x3 = fTxN<f16, 3>;
using f16x4 = fTxN<f16, 4>;
using f32x2 = fTxN<f32, 2>;
using f32x3 = fTxN<f32, 3>;
using f32x4 = fTxN<f32, 4>;

#else

namespace detail {

template <typename T, size_t N>
struct VectorTypeTraits;

template <> struct VectorTypeTraits<f16, 2> { using VectorType = f16 __attribute__((vector_size(4))); };
template <> struct VectorTypeTraits<f16, 3> { using VectorType = f16 __attribute__((vector_size(8))); };
template <> struct VectorTypeTraits<f16, 4> { using VectorType = f16 __attribute__((vector_size(8))); };

template <> struct VectorTypeTraits<f32, 2> { using VectorType = f32 __attribute__((vector_size(8))); };
template <> struct VectorTypeTraits<f32, 3> { using VectorType = f32 __attribute__((vector_size(16))); };
template <> struct VectorTypeTraits<f32, 4> { using VectorType = f32 __attribute__((vector_size(16))); };

} // namespace detail

template <typename T, size_t N>
using fTxN = detail::VectorTypeTraits<T, N>::VectorType;
using f16x2 = fTxN<f16, 2>;
using f16x3 = fTxN<f16, 3>;
using f16x4 = fTxN<f16, 4>;
using f32x2 = fTxN<f32, 2>;
using f32x3 = fTxN<f32, 3>;
using f32x4 = fTxN<f32, 4>;
#endif

template <typename T, size_t N>
union VecN;

template <size_t N>
union VecN<f16, N> {
    fTxN<f16, N> v;
    u16 raw[N];
    f16 f[N];
};

template <size_t N>
union VecN<f32, N> {
    fTxN<f32, N> v;
    u32 raw[N];
    f32 f[N];
};

using Vec2h = VecN<f16, 2>;
using Vec3h = VecN<f16, 3>;
using Vec4h = VecN<f16, 4>;
static_assert(sizeof(Vec2h) == 0x4);
static_assert(sizeof(Vec3h) == 0x8);
static_assert(sizeof(Vec4h) == 0x8);

using Vec2f = VecN<f32, 2>;
using Vec3f = VecN<f32, 3>;
using Vec4f = VecN<f32, 4>;
static_assert(sizeof(Vec2f) == 0x8);
static_assert(sizeof(Vec3f) == 0x10);
static_assert(sizeof(Vec4f) == 0x10);

struct Vec3 {
    f32 x, y, z;

    static constexpr f32 cEpsilon = 8 * std::numeric_limits<f32>::epsilon();

    constexpr f32 operator[](u32 index) const noexcept {
        switch (index) {
            case 0: return x;
            case 1: return y;
            case 2: return z;
            default: return x;
        }
    }

    constexpr Vec3 Cross(const Vec3& other) const noexcept {
        return {
            this->y * other.z - this->z * other.y,
            this->z * other.x - this->x * other.z,
            this->x * other.y - this->y * other.x
        };
    }

    constexpr f32 Dot(const Vec3& other) const noexcept {
        return this->x * other.x + this->y * other.y + this->z * other.z;
    }

    constexpr f32 SquaredLength() const noexcept {
        return x * x + y * y + z * z;
    }

    constexpr f32 Length() const noexcept {
        const f32 squareDist = SquaredLength();
        if (squareDist > cEpsilon * cEpsilon) {
            return std::sqrt(squareDist);
        } else {
            return 0.f;
        }
    }

    constexpr Vec3 operator+(const Vec3& other) const noexcept {
        return {
            this->x + other.x,
            this->y + other.y,
            this->z + other.z,
        };
    }
    
    constexpr Vec3 operator-(const Vec3& other) const noexcept {
        return {
            this->x - other.x,
            this->y - other.y,
            this->z - other.z,
        };
    }

    constexpr Vec3 operator*(const Vec3& other) const noexcept {
        return {
            this->x * other.x,
            this->y * other.y,
            this->z * other.z,
        };
    }

    constexpr Vec3 operator*(f32 scale) const noexcept {
        return {
            this->x * scale,
            this->y * scale,
            this->z * scale,
        };
    }

    constexpr void Normalize() noexcept {
        const f32 len = Length();
        if (len > 0.f) {
            x /= len;
            y /= len;
            z /= len;
        }
    }
};

struct Vec2 {
    float x, y;
};

void WriteDeltas(u32* output, u8** inputStreams, u32 streamCount, const Vec2f& value);
void WriteDeltas(u16* output, u8** inputStreams, u32 streamCount, const Vec2h& value);
void WriteDeltas(u32* output, u8** inputStreams, u32 streamCount, const Vec3f& value);
void WriteDeltas(u16* output, u8** inputStreams, u32 streamCount, const Vec3h& value);

} // namespace mc