#include "gl_panel.hpp"
#include "animation.hpp"
#include "font.hpp"
#include "model.hpp"
#include "settings.hpp"
#include "shader_sources.hpp"

#include <GLFW/glfw3.h>  // GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS/RELEASE
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace {
// Раскладка нижней панели анимаций (пиксели, GL-координаты: y=0 — низ окна).
constexpr float kPlayX = 16;    // кнопка PLAY/PAUSE
constexpr float kPlayW = 84;
constexpr float kPrevX = 112;   // кнопка PREV (предыдущий клип)
constexpr float kNextX = 172;   // кнопка NEXT (следующий клип)
constexpr float kBtnW = 52;
constexpr float kClipX = 236;   // имя клипа
constexpr float kTimelineX0 = 420;  // начало шкалы времени (конец — от ширины окна)
constexpr float kTimeRightPad = 138;  // отступ текста времени от правого края
constexpr float kLabelH = 14;   // высота подписей
// Кнопка STATS в верхней полосе (правее блока LENS с его значением).
constexpr float kStatsX = 710;
constexpr float kStatsW = 84;
}  // namespace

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
    prev_tex_ = font5x7::make_text_texture("PREV", white, 4, prev_w_, prev_h_);
    next_tex_ = font5x7::make_text_texture("NEXT", white, 4, next_w_, next_h_);
    stats_tex_ = font5x7::make_text_texture("STATS", white, 4, stats_w_, stats_h_);
}

void GlPanel::destroy() {
    if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
    if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
    quad_vao_ = quad_vbo_ = 0;
    glDeleteTextures(2, label_tex_);
    label_tex_[0] = label_tex_[1] = 0;
    if (prev_tex_) glDeleteTextures(1, &prev_tex_);
    if (next_tex_) glDeleteTextures(1, &next_tex_);
    prev_tex_ = next_tex_ = 0;
    if (stats_tex_) glDeleteTextures(1, &stats_tex_);
    stats_tex_ = 0;
    for (ValueTex& vt : stats_lines_) {
        if (vt.tex) glDeleteTextures(1, &vt.tex);
        vt.tex = 0;
        vt.s.clear();
    }
    for (auto& v : value_) {
        if (v.tex) glDeleteTextures(1, &v.tex);
        v.tex = 0;
        v.s.clear();
    }
    for (ValueTex* vt : {&play_label_, &clip_label_, &time_label_}) {
        if (vt->tex) glDeleteTextures(1, &vt->tex);
        vt->tex = 0;
        vt->s.clear();
    }
}

void GlPanel::configure(const Settings& s) {
    bar_height_ = s.bar_height;
    anim_bar_height_ = s.anim_bar_height;
    min_[0] = s.fill_min;
    max_[0] = s.fill_max;
    min_[1] = s.lens_min;
    max_[1] = s.lens_max;
    show_stats_ = s.show_stats;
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

bool GlPanel::hit_stats(double mx, double my, int fb_w, int fb_h) const {
    (void)fb_w;
    if (fb_h < bar_height_ || my < 6 || my > bar_height_ - 6) return false;
    return mx >= kStatsX && mx <= kStatsX + kStatsW;
}

float GlPanel::value_from_x(int i, double mx, int fb_w) const {
    (void)fb_w;
    const int bx = 16 + i * 340;
    const float x0 = static_cast<float>(bx + 58);   // начало шкалы
    const float x1 = static_cast<float>(bx + 250);  // конец шкалы
    const float t = std::clamp((static_cast<float>(mx) - x0) / (x1 - x0), 0.0f, 1.0f);
    return min_[i] + t * (max_[i] - min_[i]);
}

// ---------------------------------------------------------------------------
// Нижняя панель анимаций: hit-test, геометрия таймлайна, отрисовка.
// ---------------------------------------------------------------------------

int GlPanel::hit_anim(double mx, double my, int fb_w, int fb_h) const {
    if (!player_ || !player_->has_clips()) return -1;
    if (fb_h < anim_bar_height_) return -1;
    const double ly = fb_h - my;  // GLFW y вниз → GL y вверх (низ окна = 0)
    if (ly < 0 || ly > anim_bar_height_) return -1;
    const float btn_y = 6.0f;
    const float btn_h = static_cast<float>(anim_bar_height_) - 12.0f;
    const auto in_rect = [&](float x, float w) {
        return mx >= x && mx <= x + w && ly >= btn_y && ly <= btn_y + btn_h;
    };
    if (in_rect(kPlayX, kPlayW)) return kAnimPlay;
    if (in_rect(kPrevX, kBtnW)) return kAnimPrev;
    if (in_rect(kNextX, kBtnW)) return kAnimNext;
    float x0 = 0.0f, x1 = 0.0f;
    timeline_geometry(fb_w, x0, x1);
    const float cy = anim_bar_height_ * 0.5f;
    if (mx >= x0 - 6 && mx <= x1 + 6 && ly >= cy - 12 && ly <= cy + 12) return kAnimTimeline;
    return -1;
}

void GlPanel::timeline_geometry(int fb_w, float& x0, float& x1) const {
    x0 = kTimelineX0;
    // Конец шкалы — у правого края (минимум 60 px даже в узком окне).
    x1 = std::max(static_cast<float>(fb_w) - 150.0f, x0 + 60.0f);
}

float GlPanel::timeline_from_x(double mx, int fb_w) const {
    float x0 = 0.0f, x1 = 0.0f;
    timeline_geometry(fb_w, x0, x1);
    return std::clamp((static_cast<float>(mx) - x0) / (x1 - x0), 0.0f, 1.0f);
}

void GlPanel::value_text(ValueTex& vt, const std::string& text) {
    if (vt.s == text && vt.tex) return;  // строка не менялась — кэш жив
    if (vt.tex) glDeleteTextures(1, &vt.tex);
    vt.tex = font5x7::make_text_texture(text.c_str(), glm::vec3(0.85f, 0.86f, 0.88f), 4, vt.w, vt.h);
    vt.s = text;
}

void GlPanel::draw_anim_bar(int fb_w, int fb_h) {
    const SceneAnimation* c = player_->clip();
    if (!c) return;
    // Орто-проекция «в пикселях»: (0,0) — левый НИЖНИЙ угол (панель внизу).
    const glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(fb_w),
                                      0.0f, static_cast<float>(fb_h), -1.0f, 1.0f);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    solid_.use();
    glBindVertexArray(quad_vao_);

    // Подложка нижней полосы.
    rect(proj, 0, 0, fb_w, anim_bar_height_, glm::vec4(0.08f, 0.08f, 0.09f, 0.88f));

    const float btn_y = 6.0f;
    const float btn_h = static_cast<float>(anim_bar_height_) - 12.0f;
    const float label_y = (anim_bar_height_ - kLabelH) * 0.5f;
    const glm::vec4 btn_normal(0.18f, 0.19f, 0.22f, 0.95f);
    const glm::vec4 btn_hover(0.30f, 0.32f, 0.38f, 1.0f);

    // PLAY/PAUSE: подпись меняется по состоянию проигрывания.
    rect(proj, kPlayX, btn_y, kPlayW, btn_h, hover_anim_ == kAnimPlay ? btn_hover : btn_normal);
    value_text(play_label_, player_->playing ? "PAUSE" : "PLAY");
    const float play_w = kLabelH * static_cast<float>(play_label_.w) / play_label_.h;
    text(proj, play_label_.tex, play_label_.w, play_label_.h,
         kPlayX + (kPlayW - play_w) * 0.5f, label_y, kLabelH);

    // PREV / NEXT — переключение клипов по кругу.
    rect(proj, kPrevX, btn_y, kBtnW, btn_h, hover_anim_ == kAnimPrev ? btn_hover : btn_normal);
    const float prev_w = kLabelH * static_cast<float>(prev_w_) / prev_h_;
    text(proj, prev_tex_, prev_w_, prev_h_, kPrevX + (kBtnW - prev_w) * 0.5f, label_y, kLabelH);
    rect(proj, kNextX, btn_y, kBtnW, btn_h, hover_anim_ == kAnimNext ? btn_hover : btn_normal);
    const float next_w = kLabelH * static_cast<float>(next_w_) / next_h_;
    text(proj, next_tex_, next_w_, next_h_, kNextX + (kBtnW - next_w) * 0.5f, label_y, kLabelH);

    // Имя клипа: верхний регистр (шрифт только заглавные), обрезка до 18 символов.
    std::string name = c->name.empty() ? "CLIP" : c->name;
    if (name.size() > 18) name.resize(18);
    for (char& ch : name) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    value_text(clip_label_, name);
    text(proj, clip_label_.tex, clip_label_.w, clip_label_.h, kClipX, label_y, kLabelH);

    // Таймлайн: шкала, заполнение до текущего времени, ручка.
    float x0 = 0.0f, x1 = 0.0f;
    timeline_geometry(fb_w, x0, x1);
    const float t = c->duration > 0.0
        ? std::clamp(static_cast<float>(player_->time / c->duration), 0.0f, 1.0f) : 0.0f;
    const float kx = x0 + t * (x1 - x0);
    const float cy = anim_bar_height_ * 0.5f;
    const glm::vec3 accent(0.29f, 0.47f, 0.86f);
    rect(proj, x0, cy - 1.5f, x1 - x0, 3.0f, glm::vec4(0.28f, 0.29f, 0.31f, 0.9f));
    rect(proj, x0, cy - 1.5f, kx - x0, 3.0f, glm::vec4(accent, 0.95f));
    const glm::vec4 knob = (drag_timeline_ || hover_anim_ == kAnimTimeline)
        ? glm::vec4(0.92f, 0.94f, 0.97f, 1.0f)
        : glm::vec4(0.72f, 0.74f, 0.78f, 1.0f);
    rect(proj, kx - 5.0f, cy - 10.0f, 10.0f, 20.0f, knob);

    // Время / длительность справа (один знак — текстура обновляется реже).
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.1f/%.1f S", player_->time, c->duration);
    value_text(time_label_, buf);
    text(proj, time_label_.tex, time_label_.w, time_label_.h,
         static_cast<float>(fb_w) - kTimeRightPad, label_y, kLabelH);

    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

bool GlPanel::on_cursor(double x, double y, int fb_w, int fb_h, Settings& s) {
    (void)y;
    if (drag_timeline_ && player_ && player_->clip()) {
        // Тащим ползунок времени: перемотка следует за курсором.
        player_->seek(timeline_from_x(x, fb_w) * player_->clip()->duration);
        return true;
    }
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
    // Нижняя панель анимаций (видна только при наличии клипов).
    if (player_ && player_->has_clips()) {
        if (action == GLFW_PRESS) {
            const int c = hit_anim(x, y, fb_w, fb_h);
            if (c >= 0) {
                if (c == kAnimPlay) player_->toggle_play();
                else if (c == kAnimPrev) player_->prev_clip();
                else if (c == kAnimNext) player_->next_clip();
                else if (c == kAnimTimeline) {
                    drag_timeline_ = true;
                    if (player_->clip()) {
                        player_->seek(timeline_from_x(x, fb_w) * player_->clip()->duration);
                    }
                }
                return true;
            }
        } else if (action == GLFW_RELEASE && drag_timeline_) {
            drag_timeline_ = false;
            return true;
        }
    }
    if (action == GLFW_PRESS && hit_stats(x, y, fb_w, fb_h)) {
        s.show_stats = !s.show_stats;  // кнопка STATS — то же, что клавиша I
        return true;
    }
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
    const int ha = hit_anim(x, y, fb_w, fb_h);
    const bool hs = hit_stats(x, y, fb_w, fb_h);
    if (h == hover_ && ha == hover_anim_ && hs == hover_stats_) return false;
    hover_ = h;
    hover_anim_ = ha;
    hover_stats_ = hs;
    return true;
}

void GlPanel::draw(int fb_w, int fb_h, Settings& s) {
    configure(s);  // геометрия/диапазоны могли поменяться
    const float values[kSliderCount] = {s.fill_intensity, s.focal_mm};
    draw_impl(fb_w, fb_h, values, hover_, drag_);
    if (s.show_stats && model_) {
        draw_stats_overlay(fb_w, fb_h);
    }
    if (player_ && player_->has_clips()) {
        draw_anim_bar(fb_w, fb_h);
    }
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

    // Кнопка STATS: включённый оверлей подсвечен акцентным синим.
    const float btn_y = static_cast<float>(fb_h - bar_height_) + 6.0f;
    const float btn_h = static_cast<float>(bar_height_) - 12.0f;
    const glm::vec4 stats_btn = show_stats_ ? glm::vec4(accent, 0.95f)
        : hover_stats_ ? glm::vec4(0.30f, 0.32f, 0.38f, 1.0f)
                       : glm::vec4(0.18f, 0.19f, 0.22f, 0.95f);
    rect(proj, kStatsX, btn_y, kStatsW, btn_h, stats_btn);
    const float stats_lw = kLabelH * static_cast<float>(stats_w_) / stats_h_;
    text(proj, stats_tex_, stats_w_, stats_h_,
         kStatsX + (kStatsW - stats_lw) * 0.5f, btn_y + (btn_h - kLabelH) * 0.5f, kLabelH);

    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void GlPanel::draw_stats_overlay(int fb_w, int fb_h) {
    // Шрифт 5x7 знает только заглавную латиницу: TRIS / OBJS / TEX.
    const ModelStats st = model_->stats();
    char buf[3][48];
    std::snprintf(buf[0], sizeof(buf[0]), "TRIS: %zu", st.triangles);
    std::snprintf(buf[1], sizeof(buf[1]), "OBJS: %zu", st.objects);
    std::snprintf(buf[2], sizeof(buf[2]), "TEX: %zu", st.textures);
    float text_w = 0.0f;
    for (int i = 0; i < 3; ++i) {
        value_text(stats_lines_[i], buf[i]);
        text_w = std::max(text_w, kLabelH * static_cast<float>(stats_lines_[i].w) / stats_lines_[i].h);
    }

    const float pad = 8.0f, line_h = 18.0f;
    const float box_w = text_w + pad * 2.0f;
    const float box_h = line_h * 3.0f + pad * 2.0f;
    const float top = static_cast<float>(fb_h - bar_height_) - 8.0f;  // под полосой

    const glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(fb_w),
                                      0.0f, static_cast<float>(fb_h), -1.0f, 1.0f);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    solid_.use();
    glBindVertexArray(quad_vao_);
    rect(proj, 8.0f, top - box_h, box_w, box_h, glm::vec4(0.08f, 0.08f, 0.09f, 0.75f));
    for (int i = 0; i < 3; ++i) {
        const ValueTex& vt = stats_lines_[i];
        text(proj, vt.tex, vt.w, vt.h, 8.0f + pad,
             top - pad - kLabelH - i * line_h, kLabelH);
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