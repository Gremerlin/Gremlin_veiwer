#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "shader.hpp"
#include "ui_panel.hpp"

#include <string>

// ---------------------------------------------------------------------------
// GlPanel — реализация UiPanel на самописном OpenGL (без GUI-библиотек).
//
// Панель вдоль верхнего края окна с двумя ползунками:
//   0 — FILL: интенсивность заполняющего света;
//   1 — LENS: фокусное расстояние объектива в мм (сенсор 36 мм, как Blender).
//
// Всё рисуется квадами в ортографической проекции «в пикселях»: подложка,
// шкала, заполнение, ручка, подписи растровым шрифтом font5x7. Логика
// перетаскивания ползунков живёт здесь же (раньше — в main.cpp).
//
// Геометрия и диапазоны берутся из Settings (configure): высоту полосы и
// min/max ползунков можно поменять в config/viewer.ini.
// ---------------------------------------------------------------------------
class GlPanel : public UiPanel {
public:
    static constexpr int kSliderCount = 2;  // FILL и LENS

    void init() override;
    void destroy() override;
    void draw(int fb_w, int fb_h, Settings& s) override;
    bool on_cursor(double x, double y, int fb_w, int fb_h, Settings& s) override;
    bool on_mouse_button(int button, int action, double x, double y,
                         int fb_w, int fb_h, Settings& s) override;
    bool update_hover(double x, double y, int fb_w, int fb_h) override;
    bool hover() const override { return hover_ >= 0; }

    // Применить геометрию/диапазоны из настроек (вызывается и каждый кадр).
    void configure(const Settings& s);

    // Hit-test: индекс ползунка под курсором или −1 (координаты GLFW).
    int hit(double mx, double my, int fb_w, int fb_h) const;

    // Значение ползунка по позиции курсора на шкале (clamp по диапазону).
    float value_from_x(int i, double mx, int fb_w) const;

private:
    // Кэш текстуры значения: пересоздаём только когда строка изменилась.
    struct ValueTex { std::string s; GLuint tex = 0; int w = 0, h = 0; };

    // Непосредственная отрисовка (values — текущие значения ползунков).
    void draw_impl(int fb_w, int fb_h, const float values[kSliderCount], int hover, int active);

    // Сплошной прямоугольник в пиксельных координатах (орто-проекция).
    void rect(const glm::mat4& proj, float x, float y, float w, float h, const glm::vec4& color);

    // Текстурированный прямоугольник (подпись); высота h задаёт масштаб.
    void text(const glm::mat4& proj, GLuint tex, int tw, int th, float x, float y, float h);

    Shader solid_;
    Shader text_;
    GLuint quad_vao_ = 0, quad_vbo_ = 0;   // unit-quad [0,1]² для всех прямоугольников
    GLuint label_tex_[2] = {};             // подписи FILL / LENS
    int label_w_[2] = {}, label_h_[2] = {};
    ValueTex value_[2];                    // текущие значения ползунков
    int hover_ = -1;                       // ползунок под курсором
    int drag_ = -1;                        // перетаскиваемый ползунок
    int bar_height_ = 36;                  // геометрия из Settings (configure)
    float min_[2] = {0.0f, 12.0f};
    float max_[2] = {2.0f, 200.0f};
};