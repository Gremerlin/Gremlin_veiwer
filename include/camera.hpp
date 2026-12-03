#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

class OrbitCamera {
public:
    glm::vec3 target{0.0f};
    float distance = 4.0f;
    float yaw = 45.0f;
    float pitch = 20.0f;
    float min_distance = 0.05f;
    float max_distance = 500.0f;

    static glm::vec3 world_up() { return {0.0f, 0.0f, 1.0f}; }

    glm::vec3 position() const {
        const float yaw_r = glm::radians(yaw);
        const float pitch_r = glm::radians(pitch);
        return target + glm::vec3(
            distance * std::cos(pitch_r) * std::cos(yaw_r),
            distance * std::cos(pitch_r) * std::sin(yaw_r),
            distance * std::sin(pitch_r));
    }

    glm::mat4 view() const {
        return glm::lookAt(position(), target, world_up());
    }

    void orbit(float dx, float dy) {
        // Grab-стиль как в Blender: сцена следует за мышью, гизмо вращается синхронно.
        yaw -= dx * 0.35f;
        pitch = std::clamp(pitch + dy * 0.35f, -89.0f, 89.0f);
    }

    void pan(float dx, float dy, float viewport_height) {
        const float speed = distance / std::max(viewport_height, 1.0f);
        const glm::vec3 pos = position();
        const glm::vec3 forward = glm::normalize(target - pos);
        const glm::vec3 right = glm::normalize(glm::cross(forward, world_up()));
        const glm::vec3 up = glm::normalize(glm::cross(right, forward));
        target += (-right * dx + up * dy) * speed;
    }

    void zoom(float scroll) {
        distance = std::clamp(distance * (1.0f - scroll * 0.12f), min_distance, max_distance);
    }

    void fit(const glm::vec3& aabb_min, const glm::vec3& aabb_max) {
        target = (aabb_min + aabb_max) * 0.5f;
        const glm::vec3 size = aabb_max - aabb_min;
        const float radius = 0.5f * glm::length(size);
        distance = std::max(radius * 6.0f, 0.5f);
        min_distance = std::max(radius * 0.02f, 0.01f);
        max_distance = std::max(radius * 40.0f, 20.0f);
        yaw = 45.0f;
        pitch = 20.0f;
    }
};
