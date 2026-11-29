#pragma once
#include <cmath>
#include <cstdlib>

constexpr float PI = 3.14159265358979323846f;

struct Vec2 {
    float x = 0, y = 0;

    Vec2() = default;
    Vec2(float x, float y) : x(x), y(y) {}

    Vec2 operator-(const Vec2& o) const { return { x - o.x, y - o.y }; }
    Vec2 operator+(const Vec2& o) const { return { x + o.x, y + o.y }; }
    Vec2 operator*(float s) const { return { x * s, y * s }; }

    float length() const { return sqrtf(x * x + y * y); }
    float dist(const Vec2& o) const { return (*this - o).length(); }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;

    Vec3() = default;
    Vec3(float x, float y, float z) : x(x), y(y), z(z) {}

    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator*(float s) const { return { x * s, y * s, z * s }; }

    float lengthSq() const { return x * x + y * y + z * z; }
    float length() const { return sqrtf(lengthSq()); }
    float dist(const Vec3& o) const { return (*this - o).length(); }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    bool zero() const { return x == 0.f && y == 0.f && z == 0.f; }

    Vec3 cross(const Vec3& o) const {
        return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x };
    }
    Vec3 normalized() const {
        float l = length();
        return l > 1e-6f ? (*this) * (1.f / l) : Vec3{};
    }
};

// Roblox rotation matrix: world = R * local, columns are the local axes in world space
struct Mat3 {
    float m[3][3] = {};

    Vec3 column(int i) const { return { m[0][i], m[1][i], m[2][i] }; }

    Vec3 rotate(const Vec3& v) const {
        return {
            m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
            m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z
        };
    }
};

inline bool worldToScreen(const Vec3& world, const Vec3& camPos, const Mat3& camRot,
                          float fov, const Vec2& viewport, Vec2& out) {
    Vec3 delta = world - camPos;
    float depth = -delta.dot(camRot.column(2));
    if (depth <= 0.001f) return false;

    float dr = delta.dot(camRot.column(0));
    float du = delta.dot(camRot.column(1));
    float tanHalf = tanf(fov * PI / 360.f);
    float aspect = viewport.x / viewport.y;

    out.x = (viewport.x / 2.f) + (dr / (depth * tanHalf * aspect)) * (viewport.x / 2.f);
    out.y = (viewport.y / 2.f) - (du / (depth * tanHalf)) * (viewport.y / 2.f);
    return true;
}

inline float randFloat(float lo, float hi) {
    return lo + (hi - lo) * (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));
}
