#pragma once
// CoD3 Port - Core Engine Types & Utilities
// =========================================
// Tipos fundamentales, math, memory, logging, assert

#include <cstdint>
#include <cstddef>
#include <cassert>
#include <limits>
#include <type_traits>
#include <memory>
#include <string>
#include <string_view>
#include <span>
#include <array>
#include <vector>
#include <optional>
#include <variant>
#include <functional>
#include <bit>
#include <concepts>

#include <fmt/core.h>
#include <spdlog/spdlog.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/vector_angle.hpp>
#include <glm/gtx/norm.hpp>

namespace cod3 {

// -----------------------------------------------------------------------------
// VERSION & BUILD INFO
// -----------------------------------------------------------------------------
inline constexpr int VERSION_MAJOR = COD3_PORT_VERSION_MAJOR;
inline constexpr int VERSION_MINOR = COD3_PORT_VERSION_MINOR;
inline constexpr int VERSION_PATCH = COD3_PORT_VERSION_PATCH;
inline constexpr std::string_view VERSION_STRING = "0.1.0-dev";
inline constexpr std::string_view BUILD_DATE = __DATE__ " " __TIME__;
inline constexpr std::string_view GIT_COMMIT = "";  // Inyectado por CMake

// -----------------------------------------------------------------------------
// FUNDAMENTAL TYPES
// -----------------------------------------------------------------------------
using u8  = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i8  = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;
using f32 = float;
using f64 = double;
using usize = size_t;
using isize = std::ptrdiff_t;

// Handles tipados (type-safe)
template<typename Tag>
struct Handle {
    u32 value = 0;

    constexpr Handle() = default;
    constexpr explicit Handle(u32 v) : value(v) {}
    constexpr explicit operator bool() const { return value != 0; }
    constexpr bool operator==(Handle other) const { return value == other.value; }
    constexpr bool operator!=(Handle other) const { return value != other.value; }
    constexpr u32 index() const { return value & 0xFFFF; }
    constexpr u32 generation() const { return value >> 16; }
};

// Tags para handles
struct EntityTag;       using EntityHandle = Handle<EntityTag>;
struct ComponentTag;    using ComponentHandle = Handle<ComponentTag>;
struct ResourceTag;     using ResourceHandle = Handle<ResourceTag>;
struct TextureTag;      using TextureHandle = Handle<TextureTag>;
struct BufferTag;       using BufferHandle = Handle<BufferTag>;
struct PipelineTag;     using PipelineHandle = Handle<PipelineTag>;
struct ShaderTag;       using ShaderHandle = Handle<ShaderTag>;
struct SamplerTag;      using SamplerHandle = Handle<SamplerTag>;
struct MeshTag;         using MeshHandle = Handle<MeshTag>;
struct MaterialTag;     using MaterialHandle = Handle<MaterialTag>;
struct SoundTag;        using SoundHandle = Handle<SoundTag>;
struct SceneTag;        using SceneHandle = Handle<SceneTag>;

// Invalid handles
inline constexpr EntityHandle    INVALID_ENTITY{};
inline constexpr ComponentHandle INVALID_COMPONENT{};
inline constexpr ResourceHandle  INVALID_RESOURCE{};
inline constexpr TextureHandle   INVALID_TEXTURE{};
inline constexpr BufferHandle    INVALID_BUFFER{};
inline constexpr PipelineHandle  INVALID_PIPELINE{};
inline constexpr ShaderHandle    INVALID_SHADER{};
inline constexpr SamplerHandle   INVALID_SAMPLER{};
inline constexpr MeshHandle      INVALID_MESH{};
inline constexpr MaterialHandle  INVALID_MATERIAL{};
inline constexpr SoundHandle     INVALID_SOUND{};
inline constexpr SceneHandle     INVALID_SCENE{};

// -----------------------------------------------------------------------------
// MATH TYPES (wrappers sobre GLM con naming CoD-style)
// -----------------------------------------------------------------------------
using Vec2  = glm::vec<2, f32>;
using Vec3  = glm::vec<3, f32>;
using Vec4  = glm::vec<4, f32>;
using IVec2 = glm::vec<2, i32>;
using IVec3 = glm::vec<3, i32>;
using IVec4 = glm::vec<4, i32>;
using UVec2 = glm::vec<2, u32>;
using UVec3 = glm::vec<3, u32>;
using UVec4 = glm::vec<4, u32>;
using Mat3  = glm::mat<3, 3, f32>;
using Mat4  = glm::mat<4, 4, f32>;
using Quat  = glm::qua<f32>;

// Alias estilo CoD/Quake
using vec2_t  = Vec2;
using vec3_t  = Vec3;
using vec4_t  = Vec4;
using vec3_t  = Vec3;
using mat3_t  = Mat3;
using mat4_t  = Mat4;
using quat_t  = Quat;

// Constantes
inline constexpr f32 PI        = glm::pi<f32>();
inline constexpr f32 PI_2      = glm::half_pi<f32>();
inline constexpr f32 PI_4      = glm::quarter_pi<f32>();
inline constexpr f32 DEG2RAD   = PI / 180.0f;
inline constexpr f32 RAD2DEG   = 180.0f / PI;
inline constexpr f32 EPSILON   = 1e-6f;
inline constexpr f32 INFINITY_F = std::numeric_limits<f32>::infinity();

// -----------------------------------------------------------------------------
// MATH UTILITIES (inline functions, style CoD)
// -----------------------------------------------------------------------------
[[nodiscard]] inline f32 DegToRad(f32 deg) { return deg * DEG2RAD; }
[[nodiscard]] inline f32 RadToDeg(f32 rad) { return rad * RAD2DEG; }

[[nodiscard]] inline f32 Lerp(f32 a, f32 b, f32 t) { return a + (b - a) * t; }
[[nodiscard]] inline f32 Clamp(f32 v, f32 min, f32 max) { return std::max(min, std::min(max, v)); }
[[nodiscard]] inline f32 Saturate(f32 v) { return Clamp(v, 0.0f, 1.0f); }
[[nodiscard]] inline f32 SmoothStep(f32 edge0, f32 edge1, f32 x) {
    f32 t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

[[nodiscard]] inline Vec3 Lerp(const Vec3& a, const Vec3& b, f32 t) { return a + (b - a) * t; }
[[nodiscard]] inline Quat Slerp(const Quat& a, const Quat& b, f32 t) { return glm::slerp(a, b, t); }

// CoD-style vector ops
[[nodiscard]] inline Vec3 Vec3Zero() { return Vec3(0.0f); }
[[nodiscard]] inline Vec3 Vec3One()  { return Vec3(1.0f); }
[[nodiscard]] inline Vec3 Vec3Up()   { return Vec3(0.0f, 1.0f, 0.0f); }
[[nodiscard]] inline Vec3 Vec3Forward() { return Vec3(0.0f, 0.0f, -1.0f); }
[[nodiscard]] inline Vec3 Vec3Right()  { return Vec3(1.0f, 0.0f, 0.0f); }

[[nodiscard]] inline f32 Vec3Length(const Vec3& v) { return glm::length(v); }
[[nodiscard]] inline f32 Vec3LengthSq(const Vec3& v) { return glm::dot(v, v); }
[[nodiscard]] inline Vec3 Vec3Normalize(const Vec3& v) { return glm::normalize(v); }
[[nodiscard]] inline f32 Vec3Dot(const Vec3& a, const Vec3& b) { return glm::dot(a, b); }
[[nodiscard]] inline Vec3 Vec3Cross(const Vec3& a, const Vec3& b) { return glm::cross(a, b); }
[[nodiscard]] inline f32 Vec3Distance(const Vec3& a, const Vec3& b) { return glm::distance(a, b); }
[[nodiscard]] inline f32 Vec3DistanceSq(const Vec3& a, const Vec3& b) { return Vec3LengthSq(a - b); }

// Angles (CoD usa yaw/pitch/roll en grados)
struct Angles {
    f32 pitch = 0.0f;  // X rotation (up/down)
    f32 yaw   = 0.0f;  // Y rotation (left/right)
    f32 roll  = 0.0f;  // Z rotation (tilt)

    constexpr Angles() = default;
    constexpr Angles(f32 p, f32 y, f32 r) : pitch(p), yaw(y), roll(r) {}

    [[nodiscard]] Vec3 ToForward() const {
        f32 cp = std::cos(DegToRad(pitch));
        f32 sp = std::sin(DegToRad(pitch));
        f32 cy = std::cos(DegToRad(yaw));
        f32 sy = std::sin(DegToRad(yaw));
        return Vec3(cp * cy, sp, -cp * sy);
    }

    [[nodiscard]] Vec3 ToRight() const {
        f32 cy = std::cos(DegToRad(yaw));
        f32 sy = std::sin(DegToRad(yaw));
        return Vec3(sy, 0.0f, cy);
    }

    [[nodiscard]] Vec3 ToUp() const {
        f32 cp = std::cos(DegToRad(pitch));
        f32 sp = std::sin(DegToRad(pitch));
        f32 cy = std::cos(DegToRad(yaw));
        f32 sy = std::sin(DegToRad(yaw));
        return Vec3(-sp * cy, cp, sp * sy);
    }

    [[nodiscard]] Mat3 ToMat3() const {
        return Mat3(ToRight(), ToUp(), -ToForward());
    }

    [[nodiscard]] Mat4 ToMat4() const {
        return Mat4(ToMat3());
    }

    [[nodiscard]] Quat ToQuat() const {
        return Quat(glm::radians(Vec3(pitch, yaw, roll)));
    }
};

[[nodiscard]] inline Angles Vec3ToAngles(const Vec3& v) {
    if (v.x == 0.0f && v.y == 0.0f) {
        return Angles(v.z > 0 ? -90.0f : 90.0f, 0.0f, 0.0f);
    }
    f32 yaw   = RadToDeg(std::atan2(v.y, v.x));
    f32 pitch = RadToDeg(std::atan2(v.z, std::sqrt(v.x * v.x + v.y * v.y)));
    return Angles(-pitch, yaw, 0.0f);  // CoD: pitch negativo = up
}

[[nodiscard]] inline Angles QuatToAngles(const Quat& q) {
    return Vec3ToAngles(q * Vec3Forward());
}

// Bounding volumes
struct AABB {
    Vec3 mins{INFINITY_F};
    Vec3 maxs{-INFINITY_F};

    constexpr AABB() = default;
    constexpr AABB(const Vec3& min, const Vec3& max) : mins(min), maxs(max) {}

    [[nodiscard]] Vec3 Center() const { return (mins + maxs) * 0.5f; }
    [[nodiscard]] Vec3 Extents() const { return (maxs - mins) * 0.5f; }
    [[nodiscard]] f32 Radius() const { return glm::length(Extents()); }
    [[nodiscard]] bool IsValid() const { return mins.x <= maxs.x; }

    void Expand(const Vec3& p) {
        mins = glm::min(mins, p);
        maxs = glm::max(maxs, p);
    }
    void Expand(const AABB& other) {
        Expand(other.mins);
        Expand(other.maxs);
    }
    [[nodiscard]] bool Contains(const Vec3& p) const {
        return p.x >= mins.x && p.x <= maxs.x &&
               p.y >= mins.y && p.y <= maxs.y &&
               p.z >= mins.z && p.z <= maxs.z;
    }
    [[nodiscard]] bool Intersects(const AABB& other) const {
        return mins.x <= other.maxs.x && maxs.x >= other.mins.x &&
               mins.y <= other.maxs.y && maxs.y >= other.mins.y &&
               mins.z <= other.maxs.z && maxs.z >= other.mins.z;
    }
};

struct Sphere {
    Vec3 center{0.0f};
    f32  radius = 0.0f;

    constexpr Sphere() = default;
    constexpr Sphere(const Vec3& c, f32 r) : center(c), radius(r) {}

    [[nodiscard]] bool Contains(const Vec3& p) const {
        return Vec3DistanceSq(center, p) <= radius * radius;
    }
    [[nodiscard]] bool Intersects(const Sphere& other) const {
        f32 r = radius + other.radius;
        return Vec3DistanceSq(center, other.center) <= r * r;
    }
    [[nodiscard]] bool Intersects(const AABB& box) const {
        Vec3 closest = glm::clamp(center, box.mins, box.maxs);
        return Vec3DistanceSq(center, closest) <= radius * radius;
    }
};

struct Plane {
    Vec3 normal{0.0f, 1.0f, 0.0f};
    f32  dist = 0.0f;

    constexpr Plane() = default;
    constexpr Plane(const Vec3& n, f32 d) : normal(glm::normalize(n)), dist(d) {}
    constexpr Plane(const Vec3& n, const Vec3& p) : normal(glm::normalize(n)), dist(-glm::dot(n, p)) {}

    [[nodiscard]] f32 Distance(const Vec3& p) const { return glm::dot(normal, p) + dist; }
    [[nodiscard]] int Side(const Vec3& p, f32 eps = 0.01f) const {
        f32 d = Distance(p);
        if (d > eps) return 1;
        if (d < -eps) return -1;
        return 0;
    }
};

// -----------------------------------------------------------------------------
// COLOR
// -----------------------------------------------------------------------------
struct Color32 {
    u8 r, g, b, a;

    constexpr Color32() : r(0), g(0), b(0), a(255) {}
    constexpr Color32(u8 r_, u8 g_, u8 b_, u8 a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
    constexpr Color32(u32 rgba) : r(rgba >> 24), g((rgba >> 16) & 0xFF), b((rgba >> 8) & 0xFF), a(rgba & 0xFF) {}

    [[nodiscard]] constexpr u32 ToRGBA() const { return (u32(r) << 24) | (u32(g) << 16) | (u32(b) << 8) | u32(a); }
    [[nodiscard]] constexpr u32 ToABGR() const { return (u32(a) << 24) | (u32(b) << 16) | (u32(g) << 8) | u32(r); }

    [[nodiscard]] Vec3 ToVec3() const { return Vec3(r / 255.0f, g / 255.0f, b / 255.0f); }
    [[nodiscard]] Vec4 ToVec4() const { return Vec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f); }

    static constexpr Color32 FromVec3(const Vec3& v) {
        return Color32(u8(Clamp(v.x, 0, 1) * 255), u8(Clamp(v.y, 0, 1) * 255), u8(Clamp(v.z, 0, 1) * 255));
    }
    static constexpr Color32 FromVec4(const Vec4& v) {
        return Color32(u8(Clamp(v.x, 0, 1) * 255), u8(Clamp(v.y, 0, 1) * 255), u8(Clamp(v.z, 0, 1) * 255), u8(Clamp(v.w, 0, 1) * 255));
    }

    static constexpr Color32 Black() { return Color32(0, 0, 0); }
    static constexpr Color32 White() { return Color32(255, 255, 255); }
    static constexpr Color32 Red()   { return Color32(255, 0, 0); }
    static constexpr Color32 Green() { return Color32(0, 255, 0); }
    static constexpr Color32 Blue()  { return Color32(0, 0, 255); }
    static constexpr Color32 Yellow(){ return Color32(255, 255, 0); }
    static constexpr Color32 Cyan()  { return Color32(0, 255, 255); }
    static constexpr Color32 Magenta(){ return Color32(255, 0, 255); }
};

// -----------------------------------------------------------------------------
// STRING UTILITIES
// -----------------------------------------------------------------------------
using String = std::string;
using StringView = std::string_view;

[[nodiscard]] inline String Format(StringView fmt, auto&&... args) {
    return fmt::format(fmt, std::forward<decltype(args)>(args)...);
}

[[nodiscard]] inline String ToLower(StringView s) {
    String r; r.reserve(s.size());
    for (char c : s) r.push_back(std::tolower(c));
    return r;
}

[[nodiscard]] inline String ToUpper(StringView s) {
    String r; r.reserve(s.size());
    for (char c : s) r.push_back(std::toupper(c));
    return r;
}

[[nodiscard]] inline bool StartsWith(StringView s, StringView prefix) {
    return s.rfind(prefix, 0) == 0;
}

[[nodiscard]] inline bool EndsWith(StringView s, StringView suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

[[nodiscard]] inline String Replace(StringView s, StringView from, StringView to) {
    String r; r.reserve(s.size());
    size_t pos = 0;
    while (true) {
        size_t found = s.find(from, pos);
        if (found == StringView::npos) {
            r.append(s.substr(pos));
            break;
        }
        r.append(s.substr(pos, found - pos));
        r.append(to);
        pos = found + from.size();
    }
    return r;
}

// -----------------------------------------------------------------------------
// HASH (FNV-1a, compatible con CoD)
// -----------------------------------------------------------------------------
[[nodiscard]] inline u32 HashString(StringView s) {
    u32 hash = 0x811c9dc5;
    for (char c : s) {
        hash ^= static_cast<u8>(c);
        hash *= 0x01000193;
    }
    return hash;
}

[[nodiscard]] inline u64 HashString64(StringView s) {
    u64 hash = 0xcbf29ce484222325;
    for (char c : s) {
        hash ^= static_cast<u8>(c);
        hash *= 0x100000001b3;
    }
    return hash;
}

// Compile-time hash
consteval u32 HashStringCT(StringView s) {
    u32 hash = 0x811c9dc5;
    for (char c : s) {
        hash ^= static_cast<u8>(c);
        hash *= 0x01000193;
    }
    return hash;
}

#define COD3_HASH(str) ::cod3::HashStringCT(str)

// -----------------------------------------------------------------------------
// MEMORY / ALLOCATION
// -----------------------------------------------------------------------------
// Alineación estilo CoD (16-byte para SIMD, 64-byte para cache lines)
inline constexpr usize CACHE_LINE_SIZE = 64;
inline constexpr usize SIMD_ALIGNMENT = 16;

template<usize Alignment = SIMD_ALIGNMENT>
void* AlignedAlloc(usize size) {
    return std::aligned_alloc(Alignment, (size + Alignment - 1) & ~(Alignment - 1));
}

template<usize Alignment = SIMD_ALIGNMENT>
void AlignedFree(void* ptr) {
    std::free(ptr);
}

// Allocator-aware unique_ptr para memoria alineada
template<typename T, usize Alignment = SIMD_ALIGNMENT>
struct AlignedDeleter {
    void operator()(T* ptr) const {
        if (ptr) {
            ptr->~T();
            AlignedFree<Alignment>(ptr);
        }
    }
};

template<typename T, usize Alignment = SIMD_ALIGNMENT, typename... Args>
[[nodiscard]] std::unique_ptr<T, AlignedDeleter<T, Alignment>> MakeAligned(Args&&... args) {
    void* mem = AlignedAlloc<Alignment>(sizeof(T));
    return std::unique_ptr<T, AlignedDeleter<T, Alignment>>(
        new (mem) T(std::forward<Args>(args)...)
    );
}

// -----------------------------------------------------------------------------
// LOGGING & ASSERT (integration con spdlog)
// -----------------------------------------------------------------------------
namespace log {
    inline std::shared_ptr<spdlog::logger> g_logger = nullptr;

    inline void Init(const char* name = "CoD3Port") {
        g_logger = spdlog::stdout_color_mt(name);
        g_logger->set_level(spdlog::level::trace);
        g_logger->set_pattern("[%H:%M:%S.%e] [%^%l%$] [%n] %v");
    }

    inline void Shutdown() { g_logger.reset(); }
    inline std::shared_ptr<spdlog::logger> Get() { return g_logger; }

    template<typename... Args>
    inline void Trace(const char* fmt, Args&&... args) { if (g_logger) g_logger->trace(fmt, std::forward<Args>(args)...); }
    template<typename... Args>
    inline void Debug(const char* fmt, Args&&... args) { if (g_logger) g_logger->debug(fmt, std::forward<Args>(args)...); }
    template<typename... Args>
    inline void Info(const char* fmt, Args&&... args) { if (g_logger) g_logger->info(fmt, std::forward<Args>(args)...); }
    template<typename... Args>
    inline void Warn(const char* fmt, Args&&... args) { if (g_logger) g_logger->warn(fmt, std::forward<Args>(args)...); }
    template<typename... Args>
    inline void Error(const char* fmt, Args&&... args) { if (g_logger) g_logger->error(fmt, std::forward<Args>(args)...); }
    template<typename... Args>
    inline void Critical(const char* fmt, Args&&... args) { if (g_logger) g_logger->critical(fmt, std::forward<Args>(args)...); }
}

// Assert estilo CoD (Com_Error)
[[noreturn]] inline void FatalError(StringView msg, const char* file, int line) {
    log::Error("FATAL: {} ({}:{})", msg, file, line);
    std::abort();
}

#define COD3_ASSERT(cond, ...) \
    do { \
        if (!(cond)) { \
            ::cod3::log::Error("Assertion failed: {} ({}:{})", #cond, __FILE__, __LINE__); \
            ::cod3::log::Error(__VA_ARGS__); \
            __debugbreak(); \
        } \
    } while (0)

#define COD3_VERIFY(cond, ...) \
    do { \
        if (!(cond)) { \
            ::cod3::log::Error("Verify failed: {} ({}:{})", #cond, __FILE__, __LINE__); \
            ::cod3::log::Error(__VA_ARGS__); \
            return false; \
        } \
    } while (0)

#define COD3_UNREACHABLE() \
    do { \
        ::cod3::log::Critical("Unreachable code reached ({}:{})", __FILE__, __LINE__); \
        __builtin_unreachable(); \
    } while (0)

// -----------------------------------------------------------------------------
// TIME
// -----------------------------------------------------------------------------
using Timestamp = u64;  // nanoseconds since epoch

[[nodiscard]] inline Timestamp Now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::high_resolution_clock::now().time_since_epoch()
    ).count();
}

[[nodiscard]] inline f32 ToSeconds(Timestamp ns) { return ns * 1e-9f; }
[[nodiscard]] inline f32 ToMilliseconds(Timestamp ns) { return ns * 1e-6f; }
[[nodiscard]] inline Timestamp FromSeconds(f32 s) { return Timestamp(s * 1e9f); }
[[nodiscard]] inline Timestamp FromMilliseconds(f32 ms) { return Timestamp(ms * 1e6f); }

struct Timer {
    Timestamp start = 0;
    void Reset() { start = Now(); }
    [[nodiscard]] f32 ElapsedSeconds() const { return ToSeconds(Now() - start); }
    [[nodiscard]] f32 ElapsedMilliseconds() const { return ToMilliseconds(Now() - start); }
};

// -----------------------------------------------------------------------------
// RESULT / ERROR HANDLING
// -----------------------------------------------------------------------------
template<typename T>
class Result {
    std::variant<T, String> value_;

public:
    Result(const T& v) : value_(v) {}
    Result(T&& v) : value_(std::move(v)) {}
    Result(const String& err) : value_(err) {}
    Result(String&& err) : value_(std::move(err)) {}

    [[nodiscard]] bool IsOk() const { return std::holds_alternative<T>(value_); }
    [[nodiscard]] bool IsErr() const { return std::holds_alternative<String>(value_); }

    [[nodiscard]] T& Unwrap() {
        COD3_ASSERT(IsOk(), "Unwrap on Err: {}", std::get<String>(value_));
        return std::get<T>(value_);
    }
    [[nodiscard]] const T& Unwrap() const {
        COD3_ASSERT(IsOk(), "Unwrap on Err: {}", std::get<String>(value_));
        return std::get<T>(value_);
    }
    [[nodiscard]] String& UnwrapErr() { return std::get<String>(value_); }
    [[nodiscard]] const String& UnwrapErr() const { return std::get<String>(value_); }

    [[nodiscard]] T ValueOr(const T& default_) const { return IsOk() ? std::get<T>(value_) : default_; }
};

template<>
class Result<void> {
    std::optional<String> err_;

public:
    Result() = default;
    Result(const String& err) : err_(err) {}
    Result(String&& err) : err_(std::move(err)) {}

    [[nodiscard]] bool IsOk() const { return !err_.has_value(); }
    [[nodiscard]] bool IsErr() const { return err_.has_value(); }
    void Unwrap() const { COD3_ASSERT(IsOk(), "Unwrap on Err: {}", err_.value_or("unknown")); }
    [[nodiscard]] const String& UnwrapErr() const { return *err_; }
};

// -----------------------------------------------------------------------------
// NON-COPYABLE / MOVABLE BASE
// -----------------------------------------------------------------------------
class NonCopyable {
protected:
    constexpr NonCopyable() = default;
    ~NonCopyable() = default;
    NonCopyable(const NonCopyable&) = delete;
    NonCopyable& operator=(const NonCopyable&) = delete;
    NonCopyable(NonCopyable&&) = default;
    NonCopyable& operator=(NonCopyable&&) = default;
};

class NonMovable {
protected:
    constexpr NonMovable() = default;
    ~NonMovable() = default;
    NonMovable(const NonMovable&) = delete;
    NonMovable& operator=(const NonMovable&) = delete;
    NonMovable(NonMovable&&) = delete;
    NonMovable& operator=(NonMovable&&) = delete;
};

// -----------------------------------------------------------------------------
// BIT OPERATIONS
// -----------------------------------------------------------------------------
[[nodiscard]] inline u32 AlignUp(u32 value, u32 alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}
[[nodiscard]] inline u64 AlignUp(u64 value, u64 alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}
[[nodiscard]] inline usize AlignUp(usize value, usize alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

[[nodiscard]] inline bool IsPowerOfTwo(u64 v) { return v && (v & (v - 1)) == 0; }
[[nodiscard]] inline u32 NextPowerOfTwo(u32 v) {
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1;
}

// -----------------------------------------------------------------------------
// ENUM CLASS FLAGS (bitmask operators)
// -----------------------------------------------------------------------------
template<typename E>
concept EnumClass = std::is_enum_v<E>;

template<EnumClass E>
constexpr E operator|(E a, E b) { return E(std::to_underlying(a) | std::to_underlying(b)); }
template<EnumClass E>
constexpr E operator&(E a, E b) { return E(std::to_underlying(a) & std::to_underlying(b)); }
template<EnumClass E>
constexpr E operator^(E a, E b) { return E(std::to_underlying(a) ^ std::to_underlying(b)); }
template<EnumClass E>
constexpr E operator~(E a) { return E(~std::to_underlying(a)); }
template<EnumClass E>
constexpr E& operator|=(E& a, E b) { return a = a | b; }
template<EnumClass E>
constexpr E& operator&=(E& a, E b) { return a = a & b; }
template<EnumClass E>
constexpr E& operator^=(E& a, E b) { return a = a ^ b; }
template<EnumClass E>
constexpr bool HasFlag(E flags, E flag) { return (flags & flag) == flag; }

// -----------------------------------------------------------------------------
// PLATFORM ABSTRACTION (forward declarations)
// -----------------------------------------------------------------------------
struct WindowConfig {
    String title = "CoD3 Port";
    u32 width = 1920;
    u32 height = 1080;
    bool fullscreen = false;
    bool vsync = true;
    bool resizable = true;
    bool decorated = true;
    u32 msaa_samples = 1;
};

struct InputState {
    // Keyboard
    bool keys[512] = {};
    bool keys_prev[512] = {};

    // Mouse
    Vec2 mouse_pos{0.0f};
    Vec2 mouse_delta{0.0f};
    bool mouse_buttons[8] = {};
    bool mouse_buttons_prev[8] = {};
    f32 scroll_delta = 0.0f;

    // Gamepad (XInput)
    bool gamepad_connected = false;
    f32 gamepad_axes[6] = {};  // LX, LY, RX, RY, LT, RT
    bool gamepad_buttons[16] = {};

    void Update() {
        std::copy(std::begin(keys), std::end(keys), std::begin(keys_prev));
        std::copy(std::begin(mouse_buttons), std::end(mouse_buttons), std::begin(mouse_buttons_prev));
        std::copy(std::begin(gamepad_buttons), std::end(gamepad_buttons), std::begin(gamepad_buttons_prev));
        mouse_delta = {0, 0};
        scroll_delta = 0;
    }

    [[nodiscard]] bool KeyDown(u32 key) const { return key < 512 && keys[key]; }
    [[nodiscard]] bool KeyPressed(u32 key) const { return key < 512 && keys[key] && !keys_prev[key]; }
    [[nodiscard]] bool KeyReleased(u32 key) const { return key < 512 && !keys[key] && keys_prev[key]; }

    [[nodiscard]] bool MouseDown(u32 btn) const { return btn < 8 && mouse_buttons[btn]; }
    [[nodiscard]] bool MousePressed(u32 btn) const { return btn < 8 && mouse_buttons[btn] && !mouse_buttons_prev[btn]; }
    [[nodiscard]] bool MouseReleased(u32 btn) const { return btn < 8 && !mouse_buttons[btn] && mouse_buttons_prev[btn]; }

    [[nodiscard]] bool GamepadDown(u32 btn) const { return btn < 16 && gamepad_buttons[btn]; }
    [[nodiscard]] bool GamepadPressed(u32 btn) const { return btn < 16 && gamepad_buttons[btn] && !gamepad_buttons_prev[btn]; }
};

} // namespace cod3