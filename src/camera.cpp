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

void OrbitCamera::frame(const glm::vec3& aabb_min, const glm::vec3& aabb_max,
                        float aspect, float focal_mm, float fill_percent) {
    // Центр габаритного ящика — точка интереса: модель ровно по центру экрана.
    target = (aabb_min + aabb_max) * 0.5f;
    const glm::vec3 size = aabb_max - aabb_min;
    const float radius = 0.5f * glm::length(size);
    // Нижний предел зума — от габаритов модели (как в прежнем fit).
    min_distance = std::max(radius * 0.02f, 0.01f);

    // Базис экрана при ТЕКУЩИХ yaw/pitch (поворот не сбрасывается):
    // forward — взгляд камеры, right/up — оси плоскости экрана.
    const float yaw_r = glm::radians(yaw);
    const float pitch_r = glm::radians(pitch);
    const glm::vec3 to_cam(std::cos(pitch_r) * std::cos(yaw_r),
                           std::cos(pitch_r) * std::sin(yaw_r),
                           std::sin(pitch_r));
    const glm::vec3 forward = -to_cam;  // камера → target
    const glm::vec3 right = glm::normalize(glm::cross(forward, world_up()));
    const glm::vec3 up = glm::cross(right, forward);

    // Полу-тангенсы объектива — та же формула, что в Renderer (сенсор 36 мм):
    // tan(fov_x/2) = 18/f, tan(fov_y/2) = 18/(aspect·f).
    const float f = std::max(focal_mm, 1.0f);
    const float a = std::max(aspect, 0.01f);
    const float tan_x = 18.0f / f;
    const float tan_y = 18.0f / (a * f);
    // Доля окна (0..1), которую занимает модель по ограничивающей стороне.
    // Clamp — защита от мусорных значений в конфиге.
    const float p = std::clamp(fill_percent, 5.0f, 100.0f) / 100.0f;

    // Точное вписывание: проекция угла ящика в NDC при дистанции d:
    //   x_ndc = x / ((d + z)·tan_x),  y_ndc = y / ((d + z)·tan_y),
    // где x/y/z — координаты угла относительно target в базисе экрана
    // (z > 0 = дальше от камеры). Требование |ndc| ≤ p даёт нижнюю оценку
    // на d для каждого угла; берём максимум по всем 8 углам и обеим осям.
    // Так учитываются и пропорции окна, и текущий поворот, и перспектива
    // (ближние углы «крупнее» дальних) — модель всегда влезает целиком.
    float d = 0.5f;  // нижний предел для вырожденного (нулевого) ящика
    float z_min = 0.0f;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? aabb_max.x : aabb_min.x,
                               (i & 2) ? aabb_max.y : aabb_min.y,
                               (i & 4) ? aabb_max.z : aabb_min.z);
        const glm::vec3 v = corner - target;
        const float x = glm::dot(v, right);
        const float y = glm::dot(v, up);
        const float z = glm::dot(v, forward);
        z_min = std::min(z_min, z);
        d = std::max(d, std::abs(x) / (p * tan_x) - z);
        d = std::max(d, std::abs(y) / (p * tan_y) - z);
    }
    // Ближняя плоскость отсечения (Renderer: near = 0.01): ближний угол
    // ящика не должен оказаться за ней (запас ×2).
    d = std::max(d, 0.02f - z_min);
    // Верхний предел зума — от габаритов, но НЕ ниже удвоенной дистанции
    // вписывания: телеобъектив + сплюснутое окно могут требовать большого
    // отдаления, и предел не должен ломать вписывание (модель обязана влезть).
    max_distance = std::max({radius * 40.0f, d * 2.0f, 20.0f});
    distance = std::clamp(d, min_distance, max_distance);
}

void OrbitCamera::fit(const glm::vec3& aabb_min, const glm::vec3& aabb_max,
                      float aspect, float focal_mm, float fill_percent) {
    // Полный сброс: дефолтный вид (как при первом запуске) + точное вписывание.
    yaw = 45.0f;
    pitch = 20.0f;
    frame(aabb_min, aabb_max, aspect, focal_mm, fill_percent);
}