#include "gl_panel.hpp"
#include "font.hpp"
#include "settings.hpp"
#include "shader_sources.hpp"

#include <GLFW/glfw3.h>  // GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS/RELEASE
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>

void GlPanel::init() {
    solid_ = Shader(kSolidVS, kSolidFS);
    text_ = Shader(kTexturedVS, kTexturedFS);

    // Unit-quad [0,1]² (два треугольника): позиция + UV. Все прямоугольники
    // панели — этот квад, растянутый матрицей модели в нужные пиксели.
    const float verts[] = {
        0,0,0, 0,1,  1,0,0, 1,1,  1,1,0, 1,0,
        0,0,0, 0,1,  1,1,0, 1,0,  0,1,0, 0,0,
    };
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);

    const glm::vec3 white(0.85f, 0.86f, 0.88f);
    label_tex_[0] = font5x7::make_text_texture("FILL", white, 4, label_w_[0], label_h_[0]);
    label_tex_[1] = font5x7::make_text_texture("LENS", white, 4, label_w_[1], label_h_[1]);
}

void GlPanel::destroy() {
    if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
    if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
    quad_vao_ = quad_vbo_ = 0;
    glDeleteTextures(2, label_tex_);
    label_tex_[0] = label_tex_[1] = 0;
    for (auto& v : value_) {
        if (v.tex) glDeleteTextures(1, &v.tex);
        v.tex = 0;
        v.s.clear();
    }
}

void GlPanel::configure(const Settings& s) {
    bar_height_ = s.bar_height;
    min_[0] = s.fill_min;
    max_[0] = s.fill_max;
    min_[1] = s.lens_min;
    max_[1] = s.lens_max;
}

int GlPanel::hit(double mx, double my, int fb_w, int fb_h) const {
    (void)fb_w;
    // Панель занимает верхние bar_height_ пикселей (GLFW: y вниз).
    if (my < 0 || my > bar_height_ || fb_h < bar_height_) return -1;
    for (int i = 0; i < kSliderCount; ++i) {
        const int bx = 16 + i * 340;  // левый край блока ползунка
        if (mx >= bx + 50 && mx <= bx + 258) return i;
    }
    return -1;
}

float GlPanel::value_from_x(int i, double mx, int fb_w) const {
    (void)fb_w;
    const int bx = 16 + i * 340;
    const float x0 = static_cast<float>(bx + 58);   // начало шкалы
    const float x1 = static_cast<float>(bx + 250);  // конец шкалы
    const float t = std::clamp((static_cast<float>(mx) - x0) / (x1 - x0), 0.0f, 1.0f);
    return min_[i] + t * (max_[i] - min_[i]);
}

bool GlPanel::on_cursor(double x, double y, int fb_w, int fb_h, Settings& s) {
    (void)y;
    if (drag_ >= 0) {
        // Тащим ползунок: значение следует за курсором, событие поглощено.
        const float v = value_from_x(drag_, x, fb_w);
        if (drag_ == 0) s.fill_intensity = v;
        else s.focal_mm = v;
        return true;
    }
    return false;  // свободное движение — событие уходит сцене
}

bool GlPanel::on_mouse_button(int button, int action, double x, double y,
                              int fb_w, int fb_h, Settings& s) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return false;
    if (action == GLFW_PRESS) {
        const int slider = hit(x, y, fb_w, fb_h);
        if (slider < 0) return false;  // мимо ползунков — событие уходит сцене
        drag_ = slider;
        const float v = value_from_x(slider, x, fb_w);
        if (slider == 0) s.fill_intensity = v;
        else s.focal_mm = v;
        return true;
    }
    if (action == GLFW_RELEASE && drag_ >= 0) {
        drag_ = -1;
        return true;
    }
    return false;
}

bool GlPanel::update_hover(double x, double y, int fb_w, int fb_h) {
    const int h = hit(x, y, fb_w, fb_h);
    if (h == hover_) return false;
    hover_ = h;
    return true;
}

void GlPanel::draw(int fb_w, int fb_h, Settings& s) {
    configure(s);  // геометрия/диапазоны могли поменяться
    const float values[kSliderCount] = {s.fill_intensity, s.focal_mm};
    draw_impl(fb_w, fb_h, values, hover_, drag_);
}

void GlPanel::draw_impl(int fb_w, int fb_h, const float values[kSliderCount], int hover, int active) {
    // Орто-проекция «в пикселях»: (0,0) — левый нижний угол окна.
    const glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(fb_w),
                                      0.0f, static_cast<float>(fb_h), -1.0f, 1.0f);
    glDisable(GL_DEPTH_TEST);  // UI всегда поверх сцены
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    solid_.use();
    glBindVertexArray(quad_vao_);
    // Подложка панели (полупрозрачная тёмная полоса).
    rect(proj, 0, fb_h - bar_height_, fb_w, bar_height_, glm::vec4(0.08f, 0.08f, 0.09f, 0.88f));

    const glm::vec3 accent(0.29f, 0.47f, 0.86f);  // синий Blender для заполнения
    for (int i = 0; i < kSliderCount; ++i) {
        const int bx = 16 + i * 340;
        const float x0 = static_cast<float>(bx + 58);
        const float x1 = static_cast<float>(bx + 250);
        const float t = std::clamp((values[i] - min_[i]) / (max_[i] - min_[i]), 0.0f, 1.0f);
        const float kx = x0 + t * (x1 - x0);          // позиция ручки
        const float track_y = static_cast<float>(fb_h - 19);

        rect(proj, x0, track_y, x1 - x0, 3.0f, glm::vec4(0.28f, 0.29f, 0.31f, 0.9f));  // шкала
        rect(proj, x0, track_y, kx - x0, 3.0f, glm::vec4(accent, 0.95f));               // заполнение
        const glm::vec4 knob = (i == active || i == hover)
            ? glm::vec4(0.92f, 0.94f, 0.97f, 1.0f)
            : glm::vec4(0.72f, 0.74f, 0.78f, 1.0f);
        rect(proj, kx - 5.0f, static_cast<float>(fb_h - 28), 10.0f, 20.0f, knob);       // ручка

        text(proj, label_tex_[i], label_w_[i], label_h_[i],
             static_cast<float>(bx), static_cast<float>(fb_h - 25), 14.0f);

        // Значение справа: FILL с двумя знаками, LENS — целые мм.
        char buf[32];
        if (i == 0) std::snprintf(buf, sizeof(buf), "%.2f", values[0]);
        else std::snprintf(buf, sizeof(buf), "%.0f MM", values[1]);
        ValueTex& vt = value_[i];
        if (vt.s != buf) {  // пересоздаём текстуру только при изменении строки
            if (vt.tex) glDeleteTextures(1, &vt.tex);
            vt.tex = font5x7::make_text_texture(buf, glm::vec3(0.85f, 0.86f, 0.88f), 4, vt.w, vt.h);
            vt.s = buf;
        }
        text(proj, vt.tex, vt.w, vt.h, static_cast<float>(bx + 262), static_cast<float>(fb_h - 25), 14.0f);
    }

    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void GlPanel::rect(const glm::mat4& proj, float x, float y, float w, float h, const glm::vec4& color) {
    // unit-quad → прямоугольник (x,y,w,h) в пикселях.
    const glm::mat4 mvp = proj * glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) *
                          glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f));
    solid_.set_mat4("uMVP", mvp);
    glUniform4fv(glGetUniformLocation(solid_.id, "uColor"), 1, &color[0]);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void GlPanel::text(const glm::mat4& proj, GLuint tex, int tw, int th, float x, float y, float h) {
    // Ширина из пропорций текстуры, чтобы подпись не искажалась.
    const float w = h * static_cast<float>(tw) / static_cast<float>(th);
    const glm::mat4 mvp = proj * glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) *
                          glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f));
    text_.use();
    text_.set_mat4("uMVP", mvp);
    text_.set_int("uTex", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    solid_.use();  // возвращаемся к сплошному шейдеру для следующих rect()
}