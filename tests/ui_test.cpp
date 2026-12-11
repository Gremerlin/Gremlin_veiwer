// Панель GlPanel: отрисовка в скрытое окно + FBO (подложка, акцент, текст),
// hit-test ползунков и значения шкалы LENS (12 / 106 / 200 мм).
// Нижняя панель анимаций: видна только с клипами, кнопка PLAY переключает
// проигрывание, таймлайн перематывает время (drag).
// Кнопка STATS переключает оверлей статистики модели (TRIS/OBJS/TEX).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "animation.hpp"
#include "gl_panel.hpp"
#include "model.hpp"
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

    // --- Нижняя панель анимаций: привязываем плеер с одним клипом ---
    std::vector<SceneAnimation> clips(1);
    clips[0].name = "Test";
    clips[0].duration = 2.0;
    AnimationPlayer player;
    player.set_clips(&clips);
    ui.bind_animation(&player);
    ui.draw(W, H, s);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    int anim_bar = 0;
    for (int y = 0; y < s.anim_bar_height; ++y) {  // GL: y=0 — низ экрана
        for (int x = 0; x < W; ++x) {
            const size_t i = (static_cast<size_t>(y) * W + x) * 4;
            const int r = px[i], g = px[i + 1], b = px[i + 2];
            if (std::abs(r - 28) > 6 || std::abs(g - 31) > 6 || std::abs(b - 36) > 6) ++anim_bar;
        }
    }
    // Кнопка PLAY (индекс 0) и таймлайн (индекс 3) под курсором в нижней полосе.
    const int hit_play = ui.hit_anim(50, H - 18, W, H);
    const int hit_tl = ui.hit_anim(600, H - 18, W, H);
    const int hit_anim_miss = ui.hit_anim(50, 100, W, H);  // выше полосы — мимо
    // Клик по PLAY включает проигрывание.
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 50, H - 18, W, H, s);
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 50, H - 18, W, H, s);
    const bool toggled = player.playing;
    // Drag таймлайна: шкала 420..650 при W=800, длительность 2 с.
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 600, H - 18, W, H, s);
    const float seek_press = static_cast<float>(player.time);  // (600-420)/230*2 ≈ 1.565
    ui.on_cursor(500, H - 18, W, H, s);
    const float seek_drag = static_cast<float>(player.time);   // (500-420)/230*2 ≈ 0.696
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 500, H - 18, W, H, s);
    std::printf("anim_bar=%d hit_play=%d hit_tl=%d anim_miss=%d toggled=%d seek=%.3f/%.3f\n",
                anim_bar, hit_play, hit_tl, hit_anim_miss, toggled, seek_press, seek_drag);

    // --- Статистика модели: кнопка STATS (x 710..794) переключает оверлей ---
    // Модель: один квад (2 треугольника) + одна GL-текстура.
    Model model;
    std::vector<Vertex> verts(4);
    model.meshes.push_back(Model::upload(verts, {0, 1, 2, 0, 2, 3}, 0, glm::vec3(0.8f)));
    GLuint model_tex = 0;
    glGenTextures(1, &model_tex);
    model.textures_gl.push_back(model_tex);
    ui.bind_model(&model);
    const ModelStats ms = model.stats();
    const bool stats_counts = ms.triangles == 2 && ms.objects == 1 && ms.textures == 1;
    const bool hit_st = ui.hit_stats(750, 18, W, H);
    const bool hit_st_miss = !ui.hit_stats(150, 100, W, H);
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 750, 18, W, H, s);
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 750, 18, W, H, s);
    const bool stats_on = s.show_stats;
    ui.draw(W, H, s);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    // Оверлей под верхней полосой слева: GL-строки [H-114, H-44), x < 250.
    int stats_px = 0;
    for (int y = H - 114; y < H - 44; ++y) {
        for (int x = 0; x < 250; ++x) {
            const size_t i = (static_cast<size_t>(y) * W + x) * 4;
            const int r = px[i], g = px[i + 1], b = px[i + 2];
            if (std::abs(r - 28) > 6 || std::abs(g - 31) > 6 || std::abs(b - 36) > 6) ++stats_px;
        }
    }
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 750, 18, W, H, s);
    ui.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 750, 18, W, H, s);
    const bool stats_off = !s.show_stats;
    std::printf("stats: counts=%d hit=%d%d on=%d px=%d off=%d\n",
                stats_counts, hit_st, hit_st_miss, stats_on, stats_px, stats_off);

    const bool ok = bar > 10000 && accent > 50 && text > 50 &&
                    hit0 == 0 && hit1 == 1 && miss == -1 &&
                    std::fabs(mid - 106.0f) < 0.5f && lo == 12.0f && hi == 200.0f &&
                    anim_bar > 5000 && hit_play == 0 && hit_tl == 3 && hit_anim_miss == -1 &&
                    toggled && std::fabs(seek_press - 1.565f) < 0.02f &&
                    std::fabs(seek_drag - 0.696f) < 0.02f &&
                    stats_counts && hit_st && hit_st_miss &&
                    stats_on && stats_px > 300 && stats_off;
    std::printf(ok ? "PASS: панель и ползунки работают\n" : "FAIL: проблема с UI\n");

    ui.destroy();
    model.clear();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
