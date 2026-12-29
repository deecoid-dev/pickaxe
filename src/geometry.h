#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace px {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kEpsilon = 1e-4f;

inline float radians(float degrees) { return degrees * (kPi / 180.0f); }
inline float degrees(float radiansValue) { return radiansValue * (180.0f / kPi); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2() = default;
    Vec2(float xValue, float yValue) : x(xValue), y(yValue) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }
};

inline float dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
inline float cross(const Vec2& a, const Vec2& b) { return a.x * b.y - a.y * b.x; }
inline float length(const Vec2& v) { return std::sqrt(dot(v, v)); }

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3() = default;
    Vec3(float xValue, float yValue, float zValue) : x(xValue), y(yValue), z(zValue) {}
    explicit Vec3(float value) : x(value), y(value), z(value) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float& operator[](int index) { return (&x)[index]; }
    float operator[](int index) const { return (&x)[index]; }
    bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float lengthSquared(const Vec3& v) { return dot(v, v); }
inline float length(const Vec3& v) { return std::sqrt(lengthSquared(v)); }
inline Vec3 normalize(const Vec3& v) {
    const float len = length(v);
    return len > 1e-8f ? v / len : Vec3{0.0f, 0.0f, 0.0f};
}
inline bool isFinite(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct Mat4 {
    // Column-major storage, exactly like OpenGL expects it.
    float m[16] = {};

    static Mat4 identity() {
        Mat4 result;
        result.m[0] = result.m[5] = result.m[10] = result.m[15] = 1.0f;
        return result;
    }
};

Mat4 perspectiveMatrix(float fovYDegrees, float aspect, float nearPlane, float farPlane);
Mat4 lookAtMatrix(const Vec3& eye, const Vec3& target, const Vec3& up);

// Applies a column-major 4x4 matrix to a 3D point. outW receives the
// homogeneous w component so callers can reject points behind the camera.
Vec3 transformPoint(const Mat4& matrix, const Vec3& point, float& outW);

struct Plane {
    Vec3 normal{0.0f, 0.0f, 1.0f};
    float dist = 0.0f;
    bool valid = false;
};

Plane planeFromPoints(const Vec3& p0, const Vec3& p1, const Vec3& p2);
bool intersectPlanes(const Plane& a, const Plane& b, const Plane& c, Vec3& out);

struct Ray {
    Vec3 origin;
    Vec3 direction;
};

bool intersectRayTriangle(const Ray& ray, const Vec3& v0, const Vec3& v1, const Vec3& v2,
                          float& outDistance);

struct AABB {
    Vec3 minimum{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                 std::numeric_limits<float>::max()};
    Vec3 maximum{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                 std::numeric_limits<float>::lowest()};

    bool valid() const {
        return minimum.x <= maximum.x && minimum.y <= maximum.y && minimum.z <= maximum.z;
    }
    void expand(const Vec3& point) {
        minimum.x = std::min(minimum.x, point.x);
        minimum.y = std::min(minimum.y, point.y);
        minimum.z = std::min(minimum.z, point.z);
        maximum.x = std::max(maximum.x, point.x);
        maximum.y = std::max(maximum.y, point.y);
        maximum.z = std::max(maximum.z, point.z);
    }
    Vec3 center() const {
        return valid() ? (minimum + maximum) * 0.5f : Vec3{0.0f, 0.0f, 0.0f};
    }
    Vec3 size() const {
        return valid() ? maximum - minimum : Vec3{0.0f, 0.0f, 0.0f};
    }
    float radius() const { return valid() ? length(size()) * 0.5f : 0.0f; }
    bool operator==(const AABB& o) const { return minimum == o.minimum && maximum == o.maximum; }
};

// Returns vertices of a convex polygon in counter-clockwise order around the normal.
void sortPolygon(std::vector<Vec3>& points, const Vec3& normal);

// Triangulates a simple polygon (convex or concave) lying on a plane. Returns
// indices into the polygon vertex list.
std::vector<int> triangulatePolygon(const std::vector<Vec3>& polygon, const Vec3& normal);
bool pointInTriangle2D(const Vec2& point, const Vec2& a, const Vec2& b, const Vec2& c);

} // namespace px
