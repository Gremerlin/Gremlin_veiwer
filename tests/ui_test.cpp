// Панель GlPanel: отрисовка в скрытое окно + FBO (подложка, акцент, текст),
// hit-test ползунков и значения шкалы LENS (12 / 106 / 200 мм).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "gl_panel.hpp"
#include "settings.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "ui-test", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;

    const int W = 800, H = 200;
    GLuint fbo = 0, color = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;

    glViewport(0, 0, W, H);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.11f, 0.12f, 0.14f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    GlPanel ui;
    ui.init();
    Settings s;  // дефолты: fill=0.35, focal=50 — как в прежнем тесте
    ui.draw(W, H, s);

    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());

    int bar = 0, accent = 0, text = 0;
    for (int y = H - s.bar_height; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const size_t i = (static_cast<size_t>(y) * W + x) * 4;
            const int r = px[i], g = px[i + 1], b = px[i + 2];
            if (std::abs(r - 28) > 6 || std::abs(g - 31) > 6 || std::abs(b - 36) > 6) ++bar;
            if (b > 120 && b > r + 40 && b > g + 30) ++accent;
            if (r > 150 && g > 150 && b > 150) ++text;
        }
    }
    std::printf("bar pixels=%d accent=%d text=%d\n", bar, accent, text);

    const int hit0 = ui.hit(150, 18, W, H);
    const int hit1 = ui.hit(490, 18, W, H);
    const int miss = ui.hit(150, 100, W, H);
    const float mid = ui.value_from_x(1, 510.0, W);  // середина шкалы LENS: (12+200)/2 = 106
    const float lo = ui.value_from_x(1, 0.0, W);
    const float hi = ui.value_from_x(1, 800.0, W);
    std::printf("hit0=%d hit1=%d miss=%d mid=%.1f lo=%.1f hi=%.1f\n", hit0, hit1, miss, mid, lo, hi);

    const bool ok = bar > 10000 && accent > 50 && text > 50 &&
                    hit0 == 0 && hit1 == 1 && miss == -1 &&
                    std::fabs(mid - 106.0f) < 0.5f && lo == 12.0f && hi == 200.0f;
    std::printf(ok ? "PASS: панель и ползунки работают\n" : "FAIL: проблема с UI\n");

    ui.destroy();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
