// Гизмо: отрисовка в скрытое окно + FBO (цветные оси на месте), пикинг
// (грань под курсором / мимо), выравнивание Top/Bottom (screen right = +X).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "gizmo.hpp"

#include <cstdio>
#include <vector>

int main() {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "gizmo-test", nullptr, nullptr);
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
    glClearColor(0.11f, 0.12f, 0.14f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    OrbitCamera cam;  // видны грани +X, +Y, +Z
    cam.pitch = 35.0f;
    ViewGizmo gizmo;
    gizmo.init();
    gizmo.draw(cam, W, H, 50.0f);

    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());

    int red = 0, green = 0, blue = 0, drawn = 0;
    const int x0 = W - 122, y0 = H - 170;  // верхний правый угол под UI-панелью, y вверх (GL)
    for (int y = y0; y < H; ++y) {
        for (int x = x0; x < W; ++x) {
            const size_t i = (static_cast<size_t>(y) * W + x) * 4;
            const int r = px[i], g = px[i + 1], b = px[i + 2];
            if (std::abs(r - 28) > 8 || std::abs(g - 31) > 8 || std::abs(b - 36) > 8) ++drawn;
            if (r > 100 && r > g + 40 && r > b + 30) ++red;
            if (g > 100 && g > r + 30 && g > b + 30) ++green;
            if (b > 100 && b > r + 30 && b > g + 20) ++blue;
        }
    }
    std::printf("region pixels: drawn=%d red=%d green=%d blue=%d\n", drawn, red, green, blue);

    const int center_face = gizmo.pick(W - 67, 103, cam, W, H, 50.0f);
    const int outside = gizmo.pick(10, 10, cam, W, H, 50.0f);
    std::printf("pick center=%d outside=%d\n", center_face, outside);

    // Top/Bottom должны выравнивать X вправо на экране, как фронт/бок.
    bool aligned = true;
    for (int face : {4, 5}) {
        OrbitCamera vc;
        float yaw = 0.0f, pitch = 0.0f;
        ViewGizmo::view_angles(face, yaw, pitch);
        vc.yaw = yaw;
        vc.pitch = pitch;
        const glm::mat4 v = vc.view();
        const glm::vec3 right = glm::normalize(glm::vec3(v[0][0], v[1][0], v[2][0]));
        const float err = std::fabs(right.x - 1.0f) + std::fabs(right.y) + std::fabs(right.z);
        std::printf("face %d: screen right=(%.3f, %.3f, %.3f)\n", face, right.x, right.y, right.z);
        if (err > 0.05f) aligned = false;
    }

    const bool ok = drawn > 500 && red > 10 && green > 10 && blue > 10 &&
                    center_face >= 0 && outside == -1 && aligned;
    std::printf(ok ? "PASS: гизмо отрисован, оси на месте, пикинг работает, Top/Bottom выровнены\n"
                   : "FAIL: проблема с гизмо\n");

    gizmo.destroy();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glDeleteRenderbuffers(1, &depth);
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
