#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "shader.hpp"
#include "ui_panel.hpp"

#include <string>

class AnimationPlayer;

// ---------------------------------------------------------------------------
// GlPanel — реализация UiPanel на самописном OpenGL (без GUI-библиотек).
//
// Верхняя панель вдоль верхнего края окна с двумя ползунками:
//   0 — FILL: интенсивность заполняющего света;
//   1 — LENS: фокусное расстояние объектива в мм (сенсор 36 мм, как Blender).
//
// НИЖНЯЯ панель анимаций (видна только когда у модели есть клипы):
//   PLAY/PAUSE — кнопка проигрывания; PREV/NEXT — переключение клипов;
//   таймлайн — ползунок времени (перемотка); справа — время/длительность.
//   Состояние читается/меняется напрямую в AnimationPlayer (bind_animation).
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
    bool hover() const override { return hover_ >= 0 || hover_anim_ >= 0 || hover_stats_; }

    // Привязать плеер анимаций модели (nullptr = нижняя панель скрыта).
    void bind_animation(AnimationPlayer* player) override { player_ = player; }

    // Привязать модель для оверлея статистики (nullptr = оверлея нет).
    void bind_model(const Model* model) override { model_ = model; }

    // Применить геометрию/диапазоны из настроек (вызывается и каждый кадр).
    void configure(const Settings& s);

    // Hit-test: индекс ползунка под курсором или −1 (координаты GLFW).
    int hit(double mx, double my, int fb_w, int fb_h) const;

    // Значение ползунка по позиции курсора на шкале (clamp по диапазону).
    float value_from_x(int i, double mx, int fb_w) const;

    // Hit-test нижней панели анимаций: индекс контрола (AnimControl) или −1.
    int hit_anim(double mx, double my, int fb_w, int fb_h) const;

    // Hit-test кнопки STATS в верхней полосе (координаты GLFW).
    bool hit_stats(double mx, double my, int fb_w, int fb_h) const;

private:
    // Контролы нижней панели анимаций (порядок = индексы hit_anim).
    enum AnimControl { kAnimPlay = 0, kAnimPrev, kAnimNext, kAnimTimeline };

    // Кэш текстуры значения: пересоздаём только когда строка изменилась.
    struct ValueTex { std::string s; GLuint tex = 0; int w = 0, h = 0; };

    // Непосредственная отрисовка (values — текущие значения ползунков).
    void draw_impl(int fb_w, int fb_h, const float values[kSliderCount], int hover, int active);

    // Нижняя панель анимаций (вызывается из draw, если есть клипы).
    void draw_anim_bar(int fb_w, int fb_h);

    // Оверлей статистики (TRIS/OBJS/TEX) под верхней полосой слева.
    void draw_stats_overlay(int fb_w, int fb_h);

    // Геометрия шкалы таймлайна: x0..x1 в пикселях (зависит от ширины окна).
    void timeline_geometry(int fb_w, float& x0, float& x1) const;

    // Доля времени 0..1 по позиции курсора на таймлайне (clamp).
    float timeline_from_x(double mx, int fb_w) const;

    // Обновить кэш текстовой текстуры (пересоздание только при смене строки).
    void value_text(ValueTex& vt, const std::string& text);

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

    // --- нижняя панель анимаций ---
    AnimationPlayer* player_ = nullptr;    // плеер модели (не владеет)
    int anim_bar_height_ = 36;             // высота нижней полосы (Settings)
    int hover_anim_ = -1;                  // контрол анимаций под курсором
    bool drag_timeline_ = false;           // тащим ползунок времени
    GLuint prev_tex_ = 0, next_tex_ = 0;   // подписи PREV / NEXT
    int prev_w_ = 0, prev_h_ = 0, next_w_ = 0, next_h_ = 0;
    ValueTex play_label_;                  // PLAY / PAUSE (по состоянию)
    ValueTex clip_label_;                  // имя текущего клипа
    ValueTex time_label_;                  // время / длительность

    // --- статистика модели (кнопка STATS / клавиша I) ---
    const Model* model_ = nullptr;         // модель для статистики (не владеет)
    bool show_stats_ = false;              // состояние из Settings (configure)
    bool hover_stats_ = false;             // курсор над кнопкой STATS
    GLuint stats_tex_ = 0;                 // подпись STATS
    int stats_w_ = 0, stats_h_ = 0;
    ValueTex stats_lines_[3];              // строки оверлея TRIS / OBJS / TEX
};