#include "camera.hpp"

#include <glm/gtc/matrix_transform.hpp>  // glm::lookAt

#include <algorithm>  // std::clamp
#include <cmath>      // std::cos, std::sin

glm::vec3 OrbitCamera::world_up() {
    return {0.0f, 0.0f, 1.0f};
}

glm::vec3 OrbitCamera::position() const {
    // Сферические координаты → декартовы. Z-up: высота зависит от pitch,
    // проекция на пол (XY) вращается вокруг Z углом yaw.
    const float yaw_r = glm::radians(yaw);
    const float pitch_r = glm::radians(pitch);
    return target + glm::vec3(
        distance * std::cos(pitch_r) * std::cos(yaw_r),
        distance * std::cos(pitch_r) * std::sin(yaw_r),
        distance * std::sin(pitch_r));
}

glm::mat4 OrbitCamera::view() const {
    // lookAt строит матрицу «мира → камера» по позиции, цели и вертикали.
    return glm::lookAt(position(), target, world_up());
}

void OrbitCamera::orbit(float dx, float dy) {
    // Grab-стиль как в Blender: сцена следует за мышью, гизмо вращается синхронно.
    yaw -= dx * 0.35f;
    // Clamp ±89°: на ±90° lookAt вырождается (взгляд параллелен вертикали).
    pitch = std::clamp(pitch + dy * 0.35f, -89.0f, 89.0f);
}

void OrbitCamera::pan(float dx, float dy, float viewport_height) {
    // Скорость пропорциональна дистанции: вблизи сдвигаем мало, вдали — много,
    // поэтому содержимое экрана движется «за мышью» на любом зуме.
    const float speed = distance / std::max(viewport_height, 1.0f);
    const glm::vec3 pos = position();
    // Базис плоскости экрана: forward (взгляд), right (вправо), up (вверх).
    const glm::vec3 forward = glm::normalize(target - pos);
    const glm::vec3 right = glm::normalize(glm::cross(forward, world_up()));
    const glm::vec3 up = glm::normalize(glm::cross(right, forward));
    target += (-right * dx + up * dy) * speed;
}

void OrbitCamera::zoom(float scroll) {
    // Каждый «щелчок» колеса меняет дистанцию на 12%, пределы — min/max_distance.
    distance = std::clamp(distance * (1.0f - scroll * 0.12f), min_distance, max_distance);
}

void OrbitCamera::fit(const glm::vec3& aabb_min, const glm::vec3& aabb_max) {
    target = (aabb_min + aabb_max) * 0.5f;
    const glm::vec3 size = aabb_max - aabb_min;
    // Радиус описанной сферы габаритного ящика; дистанция ×6 — запас,
    // чтобы модель гарантированно влезла в кадр при объективе 50 мм.
    const float radius = 0.5f * glm::length(size);
    distance = std::max(radius * 6.0f, 0.5f);
    min_distance = std::max(radius * 0.02f, 0.01f);
    max_distance = std::max(radius * 40.0f, 20.0f);
    yaw = 45.0f;
    pitch = 20.0f;
}