// OrbitCamera::frame/fit — чистая математика, без GL и окна.
// Проверяем: F-вписывание сохраняет yaw/pitch, центрирует модель и точно
// сажает габаритный ящик в окно (все 8 углов в NDC ≤ доли заполнения,
// ограничивающая сторона — вплотную), при любых пропорциях окна и объективе.
// R-сброс возвращает дефолтные углы. Проекция — теми же матрицами, что в
// Renderer: glm::perspective(fov_y = 2·atan((36/aspect)/(2·f)), aspect, ...).
#include "camera.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>

// Проекция мировой точки в NDC реальными матрицами камеры и объектива.
static glm::vec3 project(const OrbitCamera& cam, const glm::vec3& p,
                         float aspect, float focal) {
    const float fov_y = 2.0f * std::atan((36.0f / aspect) / (2.0f * focal));
    const glm::mat4 proj = glm::perspective(fov_y, aspect, 0.01f, cam.max_distance * 4.0f);
    const glm::vec4 clip = proj * cam.view() * glm::vec4(p, 1.0f);
    return glm::vec3(clip) / clip.w;
}

int main() {
    const glm::vec3 bmin(-1.0f, -2.0f, -0.5f), bmax(1.0f, 2.0f, 0.5f);
    const glm::vec3 center = (bmin + bmax) * 0.5f;
    const float percent = 90.0f, p = percent / 100.0f;
    const float eps = 1e-3f;
    bool ok = true;

    // Разные пропорции окна (включая сильно сплюснутые) и объективы.
    const float aspects[] = {16.0f / 9.0f, 1.0f, 3.0f, 1.0f / 3.0f, 10.0f, 0.1f};
    const float focals[] = {12.0f, 50.0f, 200.0f};
    const float yaws[] = {0.0f, 123.0f}, pitches[] = {0.0f, -37.0f};

    for (float aspect : aspects) {
        for (float focal : focals) {
            for (float yaw : yaws) {
                for (float pitch : pitches) {
                    OrbitCamera cam;
                    cam.yaw = yaw;
                    cam.pitch = pitch;
                    cam.frame(bmin, bmax, aspect, focal, percent);

                    // Поворот сохранён, модель по центру.
                    ok = ok && cam.yaw == yaw && cam.pitch == pitch;
                    ok = ok && cam.target == center;
                    ok = ok && cam.distance >= cam.min_distance &&
                               cam.distance <= cam.max_distance;

                    // Все 8 углов ящика — внутри доли заполнения p по обеим осям.
                    float max_extent = 0.0f;
                    for (int i = 0; i < 8; ++i) {
                        const glm::vec3 corner((i & 1) ? bmax.x : bmin.x,
                                               (i & 2) ? bmax.y : bmin.y,
                                               (i & 4) ? bmax.z : bmin.z);
                        const glm::vec3 ndc = project(cam, corner, aspect, focal);
                        ok = ok && std::abs(ndc.x) <= p + eps &&
                                   std::abs(ndc.y) <= p + eps && ndc.z > -1.0f;
                        max_extent = std::max(max_extent,
                                              std::max(std::abs(ndc.x), std::abs(ndc.y)));
                    }
                    // Вписывание точное: ограничивающая сторона достигает p.
                    ok = ok && max_extent >= p - eps;
                }
            }
        }
    }

    // R-сброс: дефолтные углы + модель всё так же вписана.
    OrbitCamera cam;
    cam.yaw = 123.0f;
    cam.pitch = -37.0f;
    cam.fit(bmin, bmax, 16.0f / 9.0f, 50.0f, percent);
    ok = ok && cam.yaw == -45.0f && cam.pitch == 20.0f && cam.target == center;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? bmax.x : bmin.x,
                               (i & 2) ? bmax.y : bmin.y,
                               (i & 4) ? bmax.z : bmin.z);
        const glm::vec3 ndc = project(cam, corner, 16.0f / 9.0f, 50.0f);
        ok = ok && std::abs(ndc.x) <= p + eps && std::abs(ndc.y) <= p + eps;
    }

    // Clamp процента: 150 ведёт себя как 100, 0 — как 5 (защита от мусора).
    OrbitCamera c100, c150, c0, c5;
    c100.frame(bmin, bmax, 1.0f, 50.0f, 100.0f);
    c150.frame(bmin, bmax, 1.0f, 50.0f, 150.0f);
    c0.frame(bmin, bmax, 1.0f, 50.0f, 0.0f);
    c5.frame(bmin, bmax, 1.0f, 50.0f, 5.0f);
    ok = ok && c100.distance == c150.distance && c0.distance == c5.distance;

    std::printf(ok ? "PASS: вписывание точное, поворот сохраняется, сброс работает\n"
                   : "FAIL: проблема с вписыванием камеры\n");
    return ok ? 0 : 1;
}
