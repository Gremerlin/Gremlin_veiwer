// Режимы вида (IRenderMode) offscreen: скрытое окно + свой FBO.
// Геометрия — «пол + стена» под прямым углом (щель для AO), камера смотрит
// в угол. Проверки ОТНОСИТЕЛЬНЫЕ (без пиксельной точности UI):
//   Unlit     — пиксель пола равен альбедо (свет выключен);
//   Wireframe — внутренность пола = фон (рисуются только рёбра);
//   UnlitAo   — пиксель в щели заметно темнее, дальний пол ≈ не изменён,
//               фон не затеняется (вся цепочка SSAO: MRT, реконструкция
//               позиции из глубины, нормали, размытие, композит).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "camera.hpp"
#include "grid.hpp"
#include "model.hpp"
#include "renderer.hpp"
#include "settings.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

// Квад из четырёх углов с одной нормалью (процедурная геометрия, node = −1).
Mesh make_quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
               const glm::vec3& d, const glm::vec3& n, const glm::vec3& albedo) {
    const glm::vec3 corners[4] = {a, b, c, d};
    std::vector<Vertex> verts(4);
    for (int i = 0; i < 4; ++i) {
        verts[i].position = corners[i];
        verts[i].normal = n;
        verts[i].uv = glm::vec2(0.0f);
    }
    return Model::upload(verts, {0, 1, 2, 0, 2, 3}, 0, albedo);
}

}  // namespace

int main() {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "view-modes-test", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;

    const int W = 256, H = 256;
    GLuint fbo = 0, color = 0, depth = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;
    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    // Пол z=0 (y до 2) + стена y=2 (z до 3): щель вдоль линии y=2, z=0.
    const glm::vec3 albedo(0.8f);
    Model model;
    model.meshes.push_back(make_quad({-3, -3, 0}, {3, -3, 0}, {3, 2, 0}, {-3, 2, 0},
                                     {0, 0, 1}, albedo));
    model.meshes.push_back(make_quad({-3, 2, 0}, {3, 2, 0}, {3, 2, 3}, {-3, 2, 3},
                                     {0, -1, 0}, albedo));

    // Камера смотрит в угол с юга и сверху (yaw −90 = с оси −Y).
    OrbitCamera cam;
    cam.target = glm::vec3(0.0f, 1.0f, 0.5f);
    cam.distance = 10.0f;
    cam.yaw = -90.0f;
    cam.pitch = 30.0f;

    Settings s;
    s.show_grid = false;  // сетка не участвует: проверяем только модель
    Grid grid;            // не строится — show_grid = false

    Renderer renderer;
    renderer.init();

    // Проекция как в Renderer (объектив 36 мм) — для выбора пикселей.
    const float aspect = static_cast<float>(W) / H;
    const float fov_y = 2.0f * std::atan((36.0f / aspect) / (2.0f * s.focal_mm));
    const glm::mat4 proj = glm::perspective(fov_y, aspect, 0.01f, cam.max_distance * 4.0f);
    const glm::mat4 view = cam.view();
    const auto project = [&](const glm::vec3& p) {
        const glm::vec4 clip = proj * view * glm::vec4(p, 1.0f);
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        return glm::ivec2(static_cast<int>((ndc.x * 0.5f + 0.5f) * W),
                          static_cast<int>((ndc.y * 0.5f + 0.5f) * H));
    };
    const glm::ivec2 crease_px = project({0.0f, 1.95f, 0.02f});  // пол вплотную к стене
    const glm::ivec2 far_px = project({0.0f, -1.5f, 0.02f});     // пол вдали от стены
    const glm::ivec2 sky_px = project({0.0f, 2.0f, 3.6f});       // выше стены — фон
    const auto in_range = [&](glm::ivec2 p) {
        return p.x >= 2 && p.x < W - 2 && p.y >= 2 && p.y < H - 2;
    };
    if (!in_range(crease_px) || !in_range(far_px) || !in_range(sky_px)) {
        std::printf("FAIL: контрольные точки вне экрана (crease=%d,%d far=%d,%d sky=%d,%d)\n",
                    crease_px.x, crease_px.y, far_px.x, far_px.y, sky_px.x, sky_px.y);
        return 1;
    }

    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4);
    const auto render = [&](ViewMode mode) {
        s.view_mode = mode;
        renderer.draw_scene(cam, model, grid, s, W, H);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    };
    const auto sample = [&](glm::ivec2 p) {
        const size_t i = (static_cast<size_t>(p.y) * W + p.x) * 4;
        return glm::ivec3(px[i], px[i + 1], px[i + 2]);
    };
    const auto luma = [](glm::ivec3 c) { return (c.r + c.g + c.b) / 3.0f; };
    const auto near = [](glm::ivec3 c, int v, int tol) {
        return std::abs(c.r - v) <= tol && std::abs(c.g - v) <= tol && std::abs(c.b - v) <= tol;
    };

    // --- Unlit: ровное альбедо без света ---
    render(ViewMode::Unlit);
    const glm::ivec3 unlit_far = sample(far_px);
    const glm::ivec3 unlit_crease = sample(crease_px);
    const int albedo_byte = static_cast<int>(albedo.r * 255.0f + 0.5f);
    const bool unlit_flat = near(unlit_far, albedo_byte, 2) && near(unlit_crease, albedo_byte, 2);

    // --- Wireframe: внутренность квадов пустая (только рёбра) ---
    render(ViewMode::Wireframe);
    const glm::ivec3 wire_far = sample(far_px);
    const glm::ivec3 bg(28, 31, 36);  // дефолтный фон Settings
    const bool wire_empty = std::abs(wire_far.r - bg.r) <= 3 &&
                            std::abs(wire_far.g - bg.g) <= 3 &&
                            std::abs(wire_far.b - bg.b) <= 3;

    // --- UnlitAo: щель темнее, дальний пол и фон не тронуты ---
    render(ViewMode::UnlitAo);
    const glm::ivec3 ao_crease = sample(crease_px);
    const glm::ivec3 ao_far = sample(far_px);
    const glm::ivec3 ao_sky = sample(sky_px);
    // Порог 0.95 с запасом: точное значение AO зависит от GPU/драйвера.
    const bool ao_dark = luma(ao_crease) < 0.95f * luma(unlit_crease);
    const bool ao_far_same = std::fabs(luma(ao_far) - luma(unlit_far)) < 0.05f * luma(unlit_far);
    const bool ao_bg_same = std::abs(ao_sky.r - bg.r) <= 3 &&
                            std::abs(ao_sky.g - bg.g) <= 3 &&
                            std::abs(ao_sky.b - bg.b) <= 3;

    std::printf("unlit far=(%d,%d,%d) crease=(%d,%d,%d)\n",
                unlit_far.r, unlit_far.g, unlit_far.b,
                unlit_crease.r, unlit_crease.g, unlit_crease.b);
    std::printf("wire far=(%d,%d,%d) ao crease=(%d,%d,%d) far=(%d,%d,%d) sky=(%d,%d,%d)\n",
                wire_far.r, wire_far.g, wire_far.b,
                ao_crease.r, ao_crease.g, ao_crease.b,
                ao_far.r, ao_far.g, ao_far.b, ao_sky.r, ao_sky.g, ao_sky.b);
    std::printf("checks: unlit=%d wire=%d ao_dark=%d ao_far=%d ao_bg=%d\n",
                unlit_flat, wire_empty, ao_dark, ao_far_same, ao_bg_same);

    const bool ok = unlit_flat && wire_empty && ao_dark && ao_far_same && ao_bg_same;
    std::printf(ok ? "PASS: режимы вида работают (unlit/wireframe/SSAO)\n"
                   : "FAIL: проблема с режимами вида\n");

    renderer.destroy();
    model.clear();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glDeleteRenderbuffers(1, &depth);
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
