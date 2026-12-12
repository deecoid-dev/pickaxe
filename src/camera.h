#pragma once

#include "geometry.h"

namespace px {

struct Camera {
    Vec3 position{-640.0f, -640.0f, 520.0f};
    float yaw = -135.0f;
    float pitch = -26.0f;
    float fovY = 70.0f;

    Vec3 forward() const;
    Vec3 right() const;
    Vec3 up() const;
    Mat4 viewMatrix() const;
    Mat4 projectionMatrix(float aspect) const;
    Ray rayThroughViewport(const Vec2& localPosition, const Vec2& viewportSize) const;

    void clampPitch();
    void frame(const AABB& bounds, float aspect);
    void resetAt(const AABB& bounds, float aspect);
};

} // namespace px
