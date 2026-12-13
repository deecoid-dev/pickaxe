#include "geometry.h"

#include <vector>

namespace px {

Mat4 perspectiveMatrix(float fovYDegrees, float aspect, float nearPlane, float farPlane) {
    Mat4 result;
    const float f = 1.0f / std::tan(radians(fovYDegrees) * 0.5f);
    if (aspect <= 0.0001f) {
        aspect = 1.0f;
    }
    result.m[0] = f / aspect;
    result.m[5] = f;
    result.m[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    result.m[11] = -1.0f;
    result.m[14] = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);
    return result;
}

Mat4 lookAtMatrix(const Vec3& eye, const Vec3& target, const Vec3& up) {
    const Vec3 f = normalize(target - eye);
    Vec3 s = normalize(cross(f, up));
    if (lengthSquared(s) < 0.000001f) {
        s = Vec3{1.0f, 0.0f, 0.0f};
    }
    const Vec3 u = cross(s, f);

    Mat4 result = Mat4::identity();
    result.m[0] = s.x;
    result.m[4] = s.y;
    result.m[8] = s.z;
    result.m[12] = -dot(s, eye);

    result.m[1] = u.x;
    result.m[5] = u.y;
    result.m[9] = u.z;
    result.m[13] = -dot(u, eye);

    result.m[2] = -f.x;
    result.m[6] = -f.y;
    result.m[10] = -f.z;
    result.m[14] = dot(f, eye);

    return result;
}

Vec3 transformPoint(const Mat4& matrix, const Vec3& point, float& outW) {
    const float* m = matrix.m;
    outW = m[3] * point.x + m[7] * point.y + m[11] * point.z + m[15];
    return {m[0] * point.x + m[4] * point.y + m[8] * point.z + m[12],
            m[1] * point.x + m[5] * point.y + m[9] * point.z + m[13],
            m[2] * point.x + m[6] * point.y + m[10] * point.z + m[14]};
}

Plane planeFromPoints(const Vec3& p0, const Vec3& p1, const Vec3& p2) {
    Plane plane;
    const Vec3 normal = cross(p0 - p1, p2 - p1);
    const float len = length(normal);
    if (len < 1e-5f) {
        return plane;
    }
    plane.normal = normal / len;
    plane.dist = dot(plane.normal, p0);
    plane.valid = isFinite(plane.normal) && std::isfinite(plane.dist);
    return plane;
}

bool intersectPlanes(const Plane& a, const Plane& b, const Plane& c, Vec3& out) {
    const Vec3 bc = cross(b.normal, c.normal);
    const float det = dot(a.normal, bc);
    if (std::fabs(det) < 1e-6f) {
        return false;
    }
    const Vec3 ca = cross(c.normal, a.normal);
    const Vec3 ab = cross(a.normal, b.normal);
    const Vec3 p = (bc * a.dist + ca * b.dist + ab * c.dist) / det;
    if (!isFinite(p)) {
        return false;
    }
    out = p;
    return true;
}

bool intersectRayTriangle(const Ray& ray, const Vec3& v0, const Vec3& v1, const Vec3& v2,
                          float& outDistance) {
    const Vec3 edge1 = v1 - v0;
    const Vec3 edge2 = v2 - v0;
    const Vec3 h = cross(ray.direction, edge2);
    const float a = dot(edge1, h);
    if (std::fabs(a) < 1e-7f) {
        return false;
    }
    const float f = 1.0f / a;
    const Vec3 s = ray.origin - v0;
    const float u = f * dot(s, h);
    if (u < 0.0f || u > 1.0f) {
        return false;
    }
    const Vec3 q = cross(s, edge1);
    const float v = f * dot(ray.direction, q);
    if (v < 0.0f || u + v > 1.0f) {
        return false;
    }
    const float t = f * dot(edge2, q);
    if (t <= 1e-4f) {
        return false;
    }
    outDistance = t;
    return true;
}

void sortPolygon(std::vector<Vec3>& points, const Vec3& normal) {
    if (points.size() < 3) {
        return;
    }
    Vec3 center{0.0f, 0.0f, 0.0f};
    for (const Vec3& p : points) {
        center += p;
    }
    center *= 1.0f / static_cast<float>(points.size());

    Vec3 helper{0.0f, 0.0f, 1.0f};
    if (std::fabs(normal.z) > 0.95f) {
        helper = Vec3{0.0f, 1.0f, 0.0f};
    }
    const Vec3 u = normalize(cross(helper, normal));
    const Vec3 v = cross(normal, u);

    std::sort(points.begin(), points.end(), [&](const Vec3& a, const Vec3& b) {
        const Vec3 da = a - center;
        const Vec3 db = b - center;
        const float angleA = std::atan2(dot(da, v), dot(da, u));
        const float angleB = std::atan2(dot(db, v), dot(db, u));
        return angleA < angleB;
    });
}

} // namespace px
