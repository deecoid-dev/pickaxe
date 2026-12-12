#include "camera.h"

#include <algorithm>

namespace px {

Vec3 Camera::forward() const {
    const float pitchRadians = radians(pitch);
    const float yawRadians = radians(yaw);
    return {std::cos(pitchRadians) * std::cos(yawRadians),
            std::cos(pitchRadians) * std::sin(yawRadians), std::sin(pitchRadians)};
}

Vec3 Camera::right() const {
    Vec3 result = normalize(cross(forward(), Vec3{0.0f, 0.0f, 1.0f}));
    if (lengthSquared(result) < 1e-6f) {
        result = {1.0f, 0.0f, 0.0f};
    }
    return result;
}

Vec3 Camera::up() const {
    return normalize(cross(right(), forward()));
}

Mat4 Camera::viewMatrix() const {
    return lookAtMatrix(position, position + forward(), Vec3{0.0f, 0.0f, 1.0f});
}

Mat4 Camera::projectionMatrix(float aspect) const {
    return perspectiveMatrix(fovY, aspect, 1.0f, 100000.0f);
}

Ray Camera::rayThroughViewport(const Vec2& localPosition, const Vec2& viewportSize) const {
    Ray ray;
    ray.origin = position;
    if (viewportSize.x < 1.0f || viewportSize.y < 1.0f) {
        ray.direction = forward();
        return ray;
    }
    const float aspect = viewportSize.x / viewportSize.y;
    const float ndcX = (localPosition.x / viewportSize.x) * 2.0f - 1.0f;
    const float ndcY = 1.0f - (localPosition.y / viewportSize.y) * 2.0f;
    const float tanHalf = std::tan(radians(fovY) * 0.5f);
    const Vec3 direction = forward() + right() * (ndcX * aspect * tanHalf) +
                           up() * (ndcY * tanHalf);
    ray.direction = normalize(direction);
    return ray;
}

void Camera::clampPitch() {
    pitch = clampf(pitch, -89.0f, 89.0f);
}

void Camera::frame(const AABB& bounds, float aspect) {
    if (!bounds.valid()) {
        position = {-640.0f, -640.0f, 520.0f};
        yaw = -135.0f;
        pitch = -26.0f;
        return;
    }
    const Vec3 center = bounds.center();
    if (aspect <= 0.01f) {
        aspect = 1.0f;
    }
    const float tanHalfVertical = std::tan(radians(fovY) * 0.5f);
    const float tanHalfHorizontal = tanHalfVertical * aspect;
    const Vec3 viewForward = forward();
    const Vec3 viewRight = right();
    const Vec3 viewUp = up();

    const float corners[8][3] = {
        {bounds.minimum.x, bounds.minimum.y, bounds.minimum.z},
        {bounds.maximum.x, bounds.minimum.y, bounds.minimum.z},
        {bounds.minimum.x, bounds.maximum.y, bounds.minimum.z},
        {bounds.maximum.x, bounds.maximum.y, bounds.minimum.z},
        {bounds.minimum.x, bounds.minimum.y, bounds.maximum.z},
        {bounds.maximum.x, bounds.minimum.y, bounds.maximum.z},
        {bounds.minimum.x, bounds.maximum.y, bounds.maximum.z},
        {bounds.maximum.x, bounds.maximum.y, bounds.maximum.z},
    };

    float distance = 64.0f;
    for (const auto& corner : corners) {
        const Vec3 offset = Vec3{corner[0], corner[1], corner[2]} - center;
        const float alongForward = dot(offset, viewForward);
        const float horizontal =
            std::fabs(dot(offset, viewRight)) / std::max(tanHalfHorizontal, 0.05f);
        const float vertical =
            std::fabs(dot(offset, viewUp)) / std::max(tanHalfVertical, 0.05f);
        distance = std::max(distance, alongForward + std::max(horizontal, vertical));
    }
    distance = std::max(distance * 1.06f, 64.0f);
    position = center - viewForward * distance;
}

void Camera::resetAt(const AABB& bounds, float aspect) {
    yaw = -135.0f;
    pitch = -26.0f;
    frame(bounds, aspect);
}

} // namespace px
