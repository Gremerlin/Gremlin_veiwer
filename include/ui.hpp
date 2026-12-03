#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "font.hpp"
#include "shader.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

// Панель вдоль верхнего края окна с ползунками:
// 0 — интенсивность заполняющего света (0..2),
// 1 — фокусное расстояние камеры в мм (12..200, сенсор 36 мм как в Blender).
class Ui {
public:
    static constexpr int kBarHeight = 36;
    static constexpr int kSliderCount = 2;

    void init() {
        solid_ = Shader(kSolidVS, kSolidFS);
        text_ = Shader(kTexturedVS, kTexturedFS);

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

    void destroy() {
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

    static float min(int i) { return i == 0 ? 0.0f : 12.0f; }
    static float max(int i) { return i == 0 ? 2.0f : 200.0f; }

    // Координаты GLFW (y вниз). Возвращает индекс ползунка или -1.
    int hit(double mx, double my, int fb_w, int fb_h) const {
        (void)fb_w;
        if (my < 0 || my > kBarHeight || fb_h < kBarHeight) return -1;
        for (int i = 0; i < kSliderCount; ++i) {
            const int bx = 16 + i * 340;
            if (mx >= bx + 50 && mx <= bx + 258) return i;
        }
        return -1;
    }

    float value_from_x(int i, double mx, int fb_w) const {
        (void)fb_w;
        const int bx = 16 + i * 340;
        const float x0 = static_cast<float>(bx + 58);
        const float x1 = static_cast<float>(bx + 250);
        const float t = std::clamp((static_cast<float>(mx) - x0) / (x1 - x0), 0.0f, 1.0f);
        return min(i) + t * (max(i) - min(i));
    }

    void draw(int fb_w, int fb_h, const float values[kSliderCount], int hover, int active) {
        const glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(fb_w),
                                          0.0f, static_cast<float>(fb_h), -1.0f, 1.0f);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        solid_.use();
        glBindVertexArray(quad_vao_);
        rect(proj, 0, fb_h - kBarHeight, fb_w, kBarHeight, glm::vec4(0.08f, 0.08f, 0.09f, 0.88f));

        const glm::vec3 accent(0.29f, 0.47f, 0.86f);
        for (int i = 0; i < kSliderCount; ++i) {
            const int bx = 16 + i * 340;
            const float x0 = static_cast<float>(bx + 58);
            const float x1 = static_cast<float>(bx + 250);
            const float t = std::clamp((values[i] - min(i)) / (max(i) - min(i)), 0.0f, 1.0f);
            const float kx = x0 + t * (x1 - x0);
            const float track_y = static_cast<float>(fb_h - 19);

            rect(proj, x0, track_y, x1 - x0, 3.0f, glm::vec4(0.28f, 0.29f, 0.31f, 0.9f));
            rect(proj, x0, track_y, kx - x0, 3.0f, glm::vec4(accent, 0.95f));
            const glm::vec4 knob = (i == active || i == hover)
                ? glm::vec4(0.92f, 0.94f, 0.97f, 1.0f)
                : glm::vec4(0.72f, 0.74f, 0.78f, 1.0f);
            rect(proj, kx - 5.0f, static_cast<float>(fb_h - 28), 10.0f, 20.0f, knob);

            text(proj, label_tex_[i], label_w_[i], label_h_[i],
                 static_cast<float>(bx), static_cast<float>(fb_h - 25), 14.0f);

            char buf[32];
            if (i == 0) std::snprintf(buf, sizeof(buf), "%.2f", values[0]);
            else std::snprintf(buf, sizeof(buf), "%.0f MM", values[1]);
            ValueTex& vt = value_[i];
            if (vt.s != buf) {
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

private:
    struct ValueTex { std::string s; GLuint tex = 0; int w = 0, h = 0; };

    void rect(const glm::mat4& proj, float x, float y, float w, float h, const glm::vec4& color) {
        const glm::mat4 mvp = proj * glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) *
                              glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f));
        solid_.set_mat4("uMVP", mvp);
        glUniform4fv(glGetUniformLocation(solid_.id, "uColor"), 1, &color[0]);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    void text(const glm::mat4& proj, GLuint tex, int tw, int th, float x, float y, float h) {
        const float w = h * static_cast<float>(tw) / static_cast<float>(th);
        const glm::mat4 mvp = proj * glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) *
                              glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f));
        text_.use();
        text_.set_mat4("uMVP", mvp);
        text_.set_int("uTex", 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        solid_.use();
    }

    Shader solid_;
    Shader text_;
    GLuint quad_vao_ = 0, quad_vbo_ = 0;
    GLuint label_tex_[2] = {};
    int label_w_[2] = {}, label_h_[2] = {};
    ValueTex value_[2];
};
