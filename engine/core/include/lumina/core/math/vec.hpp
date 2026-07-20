#pragma once

#include <cmath>

namespace lumina::core {

// Hand-rolled vectors with a glm-compatible API and layout, so glm stays a
// drop-in fallback and data can be uploaded to GL without translation.
// Float-only: the engine has no need for double/integer vectors yet.

struct vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr vec2() = default;
    constexpr vec2(float x_, float y_) : x(x_), y(y_) {}
    constexpr explicit vec2(float s) : x(s), y(s) {}

    constexpr float       &operator[](int i) { return i == 0 ? x : y; }
    constexpr const float &operator[](int i) const { return i == 0 ? x : y; }
};

struct vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr vec3() = default;
    constexpr vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    constexpr explicit vec3(float s) : x(s), y(s), z(s) {}
    constexpr vec3(vec2 xy, float z_) : x(xy.x), y(xy.y), z(z_) {}

    constexpr float &operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    constexpr const float &operator[](int i) const {
        return i == 0 ? x : (i == 1 ? y : z);
    }
};

struct vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    constexpr vec4() = default;
    constexpr vec4(float x_, float y_, float z_, float w_)
        : x(x_), y(y_), z(z_), w(w_) {}
    constexpr explicit vec4(float s) : x(s), y(s), z(s), w(s) {}
    constexpr vec4(vec3 xyz, float w_) : x(xyz.x), y(xyz.y), z(xyz.z), w(w_) {}

    constexpr vec3 xyz() const { return vec3{x, y, z}; }

    constexpr float &operator[](int i) {
        return i == 0 ? x : (i == 1 ? y : (i == 2 ? z : w));
    }
    constexpr const float &operator[](int i) const {
        return i == 0 ? x : (i == 1 ? y : (i == 2 ? z : w));
    }
};

// --- vec2 arithmetic --------------------------------------------------------
constexpr vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr vec2 operator-(vec2 a, vec2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr vec2 operator*(vec2 a, float s) { return {a.x * s, a.y * s}; }
constexpr vec2 operator*(float s, vec2 a) { return a * s; }
constexpr vec2 operator/(vec2 a, float s) { return {a.x / s, a.y / s}; }
constexpr vec2 operator-(vec2 a) { return {-a.x, -a.y}; }
constexpr bool operator==(vec2 a, vec2 b) { return a.x == b.x && a.y == b.y; }

// --- vec3 arithmetic --------------------------------------------------------
constexpr vec3 operator+(vec3 a, vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
constexpr vec3 operator-(vec3 a, vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
constexpr vec3 operator*(vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
constexpr vec3 operator*(float s, vec3 a) { return a * s; }
/// Component-wise (Hadamard) product — used for color/scale modulation.
constexpr vec3 operator*(vec3 a, vec3 b) {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}
constexpr vec3 operator/(vec3 a, float s) {
    return {a.x / s, a.y / s, a.z / s};
}
constexpr vec3 operator-(vec3 a) { return {-a.x, -a.y, -a.z}; }
constexpr bool operator==(vec3 a, vec3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
constexpr vec3 &operator+=(vec3 &a, vec3 b) { return a = a + b; }
constexpr vec3 &operator-=(vec3 &a, vec3 b) { return a = a - b; }
constexpr vec3 &operator*=(vec3 &a, float s) { return a = a * s; }

// --- vec4 arithmetic --------------------------------------------------------
constexpr vec4 operator+(vec4 a, vec4 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}
constexpr vec4 operator-(vec4 a, vec4 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
}
constexpr vec4 operator*(vec4 a, float s) {
    return {a.x * s, a.y * s, a.z * s, a.w * s};
}
constexpr vec4 operator*(float s, vec4 a) { return a * s; }
constexpr vec4 operator/(vec4 a, float s) {
    return {a.x / s, a.y / s, a.z / s, a.w / s};
}
constexpr vec4 operator-(vec4 a) { return {-a.x, -a.y, -a.z, -a.w}; }
constexpr bool operator==(vec4 a, vec4 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

// --- geometric functions ----------------------------------------------------
constexpr float dot(vec2 a, vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr float dot(vec3 a, vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
constexpr float dot(vec4 a, vec4 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

/// Right-handed cross product: cross(x, y) == z.
constexpr vec3 cross(vec3 a, vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

inline float length(vec2 v) { return std::sqrt(dot(v, v)); }
inline float length(vec3 v) { return std::sqrt(dot(v, v)); }
inline float length(vec4 v) { return std::sqrt(dot(v, v)); }

/// Squared length — avoids the sqrt when only comparing magnitudes.
constexpr float lengthSquared(vec3 v) { return dot(v, v); }

inline vec2 normalize(vec2 v) { return v / length(v); }
inline vec3 normalize(vec3 v) { return v / length(v); }
inline vec4 normalize(vec4 v) { return v / length(v); }

inline float distance(vec3 a, vec3 b) { return length(a - b); }

constexpr vec3 lerp(vec3 a, vec3 b, float t) { return a + (b - a) * t; }

} // namespace lumina::core
