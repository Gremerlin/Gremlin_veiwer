#include "gizmo.hpp"
#include "font.hpp"
#include "shader_sources.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>  // offsetof
#include <vector>

void ViewGizmo::init() {
    // Базис каждой грани: n — нормаль, u/v — оси «вправо/вверх» грани.
    const glm::vec3 n[kFaceCount] = {
        {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
    };
    const glm::vec3 u[kFaceCount] = {
        {0,1,0}, {0,-1,0}, {-1,0,0}, {1,0,0}, {1,0,0}, {1,0,0}
    };
    const glm::vec3 v[kFaceCount] = {
        {0,0,1}, {0,0,1}, {0,0,1}, {0,0,1}, {0,1,0}, {0,-1,0}
    };

    // Куб [−1,1]³: 4 вершины на грань, 2 треугольника. Подписи — квады
    // чуть выше поверхности грани (n × 1.002), чтобы не было z-fighting.
    std::vector<glm::vec3> cube;
    std::vector<unsigned> cube_idx;
    std::vector<LabelVert> labels;
    for (int f = 0; f < kFaceCount; ++f) {
        const unsigned base = static_cast<unsigned>(cube.size());
        cube.push_back(n[f] - u[f] - v[f]);
        cube.push_back(n[f] + u[f] - v[f]);
        cube.push_back(n[f] + u[f] + v[f]);
        cube.push_back(n[f] - u[f] + v[f]);
        cube_idx.insert(cube_idx.end(), {base, base+1, base+2, base, base+2, base+3});

        const glm::vec3 c = n[f] * 1.002f;
        const float w = 0.56f, h = 0.42f;
        labels.push_back({c - u[f]*w + v[f]*h, {0,0}});
        labels.push_back({c + u[f]*w + v[f]*h, {1,0}});
        labels.push_back({c + u[f]*w - v[f]*h, {1,1}});
        labels.push_back({c - u[f]*w + v[f]*h, {0,0}});
        labels.push_back({c + u[f]*w - v[f]*h, {1,1}});
        labels.push_back({c - u[f]*w - v[f]*h, {0,1}});
    }
    glGenVertexArrays(1, &cube_vao_);
    glGenBuffers(1, &cube_vbo_);
    glGenBuffers(1, &cube_ebo_);
    glBindVertexArray(cube_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, cube_vbo_);
    glBufferData(GL_ARRAY_BUFFER, cube.size() * sizeof(glm::vec3), cube.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, cube_ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, cube_idx.size() * sizeof(unsigned), cube_idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);

    glGenVertexArrays(1, &label_vao_);
    glGenBuffers(1, &label_vbo_);
    glBindVertexArray(label_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, label_vbo_);
    glBufferData(GL_ARRAY_BUFFER, labels.size() * sizeof(LabelVert), labels.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LabelVert), reinterpret_cast<void*>(offsetof(LabelVert, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(LabelVert), reinterpret_cast<void*>(offsetof(LabelVert, uv)));

    // Рёбра куба: 12 линий (GL_LINES) поверх полупрозрачных граней.
    const glm::vec3 corners[8] = {
        {-1,-1,-1}, {1,-1,-1}, {1,1,-1}, {-1,1,-1},
        {-1,-1,1}, {1,-1,1}, {1,1,1}, {-1,1,1}
    };
    const int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0}, {4,5},{5,6},{6,7},{7,4}, {0,4},{1,5},{2,6},{3,7}
    };
    std::vector<glm::vec3> lines;
    for (auto& e : edges) {
        lines.push_back(corners[e[0]]);
        lines.push_back(corners[e[1]]);
    }
    glGenVertexArrays(1, &edge_vao_);
    glGenBuffers(1, &edge_vbo_);
    glBindVertexArray(edge_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, edge_vbo_);
    glBufferData(GL_ARRAY_BUFFER, lines.size() * sizeof(glm::vec3), lines.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glBindVertexArray(0);

    // Цвета осей Blender: X красный, Y зелёный, Z синий; отрицательные ×0.55.
    const glm::vec3 axis_color[3] = {
        {0.91f, 0.26f, 0.35f}, {0.38f, 0.78f, 0.33f}, {0.29f, 0.47f, 0.86f}
    };
    for (int f = 0; f < kFaceCount; ++f) {
        const int axis = f / 2;
        const bool positive = (f % 2) == 0;
        glm::vec3 col = axis_color[axis];
        if (!positive) col *= 0.55f;
        const char label[3] = {positive ? '+' : '-', "XYZ"[axis], '\0'};
        int tw = 0, th = 0;
        label_tex_[f] = font5x7::make_text_texture(label, col, 10, tw, th);
    }

    solid_ = Shader(kSolidVS, kSolidFS);
    label_ = Shader(kTexturedVS, kTexturedFS);
}

void ViewGizmo::destroy() {
    if (cube_vao_) glDeleteVertexArrays(1, &cube_vao_);
    if (label_vao_) glDeleteVertexArrays(1, &label_vao_);
    if (edge_vao_) glDeleteVertexArrays(1, &edge_vao_);
    if (cube_vbo_) glDeleteBuffers(1, &cube_vbo_);
    if (cube_ebo_) glDeleteBuffers(1, &cube_ebo_);
    if (label_vbo_) glDeleteBuffers(1, &label_vbo_);
    if (edge_vbo_) glDeleteBuffers(1, &edge_vbo_);
    glDeleteTextures(kFaceCount, label_tex_);
    cube_vao_ = label_vao_ = edge_vao_ = 0;
    cube_vbo_ = cube_ebo_ = label_vbo_ = edge_vbo_ = 0;
    std::fill(label_tex_, label_tex_ + kFaceCount, 0);
}

void ViewGizmo::configure(int max_size, int margin, int top_margin) {
    max_size_ = max_size;
    margin_ = margin;
    top_margin_ = top_margin;
}

void ViewGizmo::set_hover(int face) { hover_ = face; }
int ViewGizmo::hover() const { return hover_; }

void ViewGizmo::draw(const OrbitCamera& cam, int fb_w, int fb_h, float focal_mm) {
    int size, x0, y0;
    region(fb_w, fb_h, size, x0, y0);

    // Рисуем только в своём квадрате: scissor обрезает пиксели, viewport
    // задаёт систему координат. Буфер глубы очищаем — куб всегда поверх сцены.
    glEnable(GL_SCISSOR_TEST);
    glScissor(x0, y0, size, size);
    glViewport(x0, y0, size, size);
    glClear(GL_DEPTH_BUFFER_BIT);

    float fov = 0.0f, dist = 0.0f;
    lens(focal_mm, fov, dist);
    // Поворот вида сцены (без переноса) + отъезд назад на dist:
    // куб показывает ту же ориентацию, что и камера вьюпорта.
    glm::mat4 rot = cam.view();
    rot[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const glm::mat4 view = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -dist)) * rot;
    const glm::mat4 proj = glm::perspective(fov, 1.0f, 0.05f, dist * 4.0f);
    const glm::mat4 vp = proj * view;

    // Сортировка граней по глубине: дальние рисуем первыми (прозрачность).
    int order[kFaceCount];
    for (int f = 0; f < kFaceCount; ++f) order[f] = f;
    const glm::vec3 normals[kFaceCount] = {
        {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
    };
    std::sort(order, order + kFaceCount, [&](int a, int b) {
        return (view * glm::vec4(normals[a], 1.0f)).z < (view * glm::vec4(normals[b], 1.0f)).z;
    });

    glDisable(GL_CULL_FACE);  // видны и дальние (внутренние) грани куба
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);    // прозрачные грани не пишут в буфер глубины

    solid_.use();
    solid_.set_mat4("uMVP", vp);
    glBindVertexArray(cube_vao_);
    for (int f : order) {
        const glm::vec4 fill = (f == hover_)
            ? glm::vec4(0.34f, 0.35f, 0.37f, 0.8f)
            : glm::vec4(0.16f, 0.16f, 0.17f, 0.55f);
        glUniform4fv(glGetUniformLocation(solid_.id, "uColor"), 1, &fill[0]);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT,
                       reinterpret_cast<void*>(static_cast<size_t>(f) * 6 * sizeof(unsigned)));
    }

    label_.use();
    label_.set_mat4("uMVP", vp);
    label_.set_int("uTex", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(label_vao_);
    for (int f : order) {
        glBindTexture(GL_TEXTURE_2D, label_tex_[f]);
        glDrawArrays(GL_TRIANGLES, f * 6, 6);
    }

    solid_.use();
    solid_.set_mat4("uMVP", vp);
    const glm::vec4 edge(0.8f, 0.82f, 0.85f, 0.4f);
    glUniform4fv(glGetUniformLocation(solid_.id, "uColor"), 1, &edge[0]);
    glBindVertexArray(edge_vao_);
    glDrawArrays(GL_LINES, 0, 24);

    // Восстанавливаем состояние GL для остальной сцены.
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, fb_w, fb_h);
}

int ViewGizmo::pick(double mx, double my, const OrbitCamera& cam, int fb_w, int fb_h, float focal_mm) const {
    int size, x0, y0;
    region(fb_w, fb_h, size, x0, y0);
    // GLFW: y вниз; регион в GL-координатах (y вверх) → пересчитываем верх.
    const double top = fb_h - y0 - size;
    if (mx < x0 || mx > x0 + size || my < top || my > top + size) return -1;
    // Курсор → NDC (−1..1) внутри региона.
    const float nx = static_cast<float>((mx - x0) / size) * 2.0f - 1.0f;
    const float ny = 1.0f - static_cast<float>((my - top) / size) * 2.0f;

    float fov = 0.0f, dist = 0.0f;
    lens(focal_mm, fov, dist);
    const float t = std::tan(fov * 0.5f);
    // Луч в локальном пространстве куба: камера на (0,0,dist), повёрнута
    // обратно поворотом вида (transpose = inverse для матрицы вращения).
    glm::mat4 rot = cam.view();
    rot[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const glm::mat3 inv = glm::transpose(glm::mat3(rot));
    const glm::vec3 o = inv * glm::vec3(0.0f, 0.0f, dist);
    const glm::vec3 d = inv * glm::normalize(glm::vec3(nx * t, ny * t, -1.0f));

    // Slab-тест: пересечение луча с кубом [−1,1]³ по каждой оси.
    // Запоминаем ось и знак грани, где луч ВОШЁЛ в куб — это и есть грань.
    float tmin = -1e30f, tmax = 1e30f;
    int axis = -1;
    float sign = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-8f) {
            if (o[i] < -1.0f || o[i] > 1.0f) return -1;
            continue;
        }
        float t1 = (-1.0f - o[i]) / d[i];
        float t2 = (1.0f - o[i]) / d[i];
        float s = -1.0f;
        if (t1 > t2) { std::swap(t1, t2); s = 1.0f; }
        if (t1 > tmin) { tmin = t1; axis = i; sign = s; }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return -1;
    }
    if (axis < 0 || tmax < 0.0f) return -1;
    return axis * 2 + (sign > 0.0f ? 0 : 1);
}

void ViewGizmo::view_angles(int face, float& yaw, float& pitch) {
    switch (face) {
        case 0: yaw = 0.0f; pitch = 0.0f; break;      // +X
        case 1: yaw = 180.0f; pitch = 0.0f; break;    // −X
        case 2: yaw = 90.0f; pitch = 0.0f; break;     // +Y
        case 3: yaw = -90.0f; pitch = 0.0f; break;    // −Y = «спереди»
        case 4: yaw = -90.0f; pitch = 89.0f; break;   // +Z = Top (X вправо, Y вверх)
        default: yaw = -90.0f; pitch = -89.0f; break; // −Z = Bottom (X вправо, Y вниз)
    }
}

void ViewGizmo::lens(float focal_mm, float& fov, float& dist) {
    // Сенсор 36 мм, квадратный регион → half-size 18 мм.
    fov = 2.0f * std::atan(18.0f / focal_mm);
    // Дистанция подбирается под размер куба; на широких углах не даём
    // камере оказаться внутри куба.
    dist = std::max(kExtent / std::tan(fov * 0.5f), 2.5f);
}

void ViewGizmo::region(int fb_w, int fb_h, int& size, int& x0, int& y0) const {
    size = std::min({max_size_, fb_w / 2, fb_h / 2});
    x0 = fb_w - size - margin_;
    y0 = fb_h - size - top_margin_;  // под панелью ползунков
}