#include "uv_view.hpp"
#include "model.hpp"
#include "settings.hpp"
#include "shader_sources.hpp"

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------
// Детектор проблем UV (чистый CPU, без GL) — см. комментарий в uv_view.hpp.
// ---------------------------------------------------------------------------
void build_uv_lines(const std::vector<glm::vec2>& uv,
                    const std::vector<unsigned>& indices,
                    std::vector<glm::vec3>& normal,
                    std::vector<glm::vec3>& out,
                    std::vector<glm::vec3>& flipped) {
    normal.clear();
    out.clear();
    flipped.clear();

    // Знаковая (удвоенная) площадь треугольника в UV.
    const auto area_of = [&](unsigned ia, unsigned ib, unsigned ic) {
        const glm::vec2& a = uv[ia];
        const glm::vec2& b = uv[ib];
        const glm::vec2& c = uv[ic];
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    };
    const auto valid = [&](unsigned ia, unsigned ib, unsigned ic) {
        return ia < uv.size() && ib < uv.size() && ic < uv.size();
    };

    // ПРОХОД 1: доминирующий обход модели — по суммарной абсолютной площади
    // положительных и отрицательных треугольников. Относительный детектор не
    // зависит от конвенции формата (переворот V у Assimp/glTF зеркалит обход
    // всех треугольников сразу — это не «вывернутые острова»).
    double pos_sum = 0.0, neg_sum = 0.0;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const unsigned ia = indices[i], ib = indices[i + 1], ic = indices[i + 2];
        if (!valid(ia, ib, ic)) continue;
        const float area = area_of(ia, ib, ic);
        if (area > 0.0f) pos_sum += area;
        else neg_sum += -static_cast<double>(area);
    }
    const bool dominant_positive = (pos_sum >= neg_sum);

    // ПРОХОД 2: классификация и генерация рёбер.
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const unsigned ia = indices[i], ib = indices[i + 1], ic = indices[i + 2];
        if (!valid(ia, ib, ic)) continue;   // битые индексы
        const glm::vec2& a = uv[ia];
        const glm::vec2& b = uv[ib];
        const glm::vec2& c = uv[ic];

        // Любой UV треугольника вне квадрата [0,1] — приоритетная проблема.
        const bool outside =
            a.x < 0.0f || a.x > 1.0f || a.y < 0.0f || a.y > 1.0f ||
            b.x < 0.0f || b.x > 1.0f || b.y < 0.0f || b.y > 1.0f ||
            c.x < 0.0f || c.x > 1.0f || c.y < 0.0f || c.y > 1.0f;

        const float area = area_of(ia, ib, ic);
        // Вывернутый: обход противоположен доминирующему; вырожденный: площадь 0.
        const bool is_flipped = (area == 0.0f) || ((area > 0.0f) != dominant_positive);

        std::vector<glm::vec3>* group = outside ? &out : (is_flipped ? &flipped : &normal);
        // Три ребра треугольника: (a,b), (b,c), (c,a) — по два конца на ребро.
        group->push_back(glm::vec3(a, 0.0f));
        group->push_back(glm::vec3(b, 0.0f));
        group->push_back(glm::vec3(b, 0.0f));
        group->push_back(glm::vec3(c, 0.0f));
        group->push_back(glm::vec3(c, 0.0f));
        group->push_back(glm::vec3(a, 0.0f));
    }
}

// ---------------------------------------------------------------------------
// Жизненный цикл
// ---------------------------------------------------------------------------

UvView::UvView(const Model& model, const Settings& settings)
    : model_(model), settings_(settings) {}

void UvView::init(int fb_w, int fb_h) {
    (void)fb_w; (void)fb_h;
    // Шейдеры из общих текстов (shader_sources.hpp) — как у gizmo/gl_panel.
    line_shader_ = Shader(kLineVertexShader, kLineFragmentShader);
    tex_shader_ = Shader(kTexturedVS, kTexturedFS);

    // unit-quad [0,1]² для фона-текстуры: pos(vec3) + uv(vec2), 2 треугольника.
    const float quad[] = {
        // x, y, z,  u, v
        0.0f, 0.0f, 0.0f,  0.0f, 0.0f,
        1.0f, 0.0f, 0.0f,  1.0f, 0.0f,
        1.0f, 1.0f, 0.0f,  1.0f, 1.0f,
        0.0f, 0.0f, 0.0f,  0.0f, 0.0f,
        1.0f, 1.0f, 0.0f,  1.0f, 1.0f,
        0.0f, 1.0f, 0.0f,  0.0f, 1.0f,
    };
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
}

void UvView::destroy() {
    clear_meshes();
    if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
    if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
    quad_vao_ = quad_vbo_ = 0;
    if (line_shader_.id) glDeleteProgram(line_shader_.id);
    if (tex_shader_.id) glDeleteProgram(tex_shader_.id);
    line_shader_.id = tex_shader_.id = 0;
}

void UvView::on_enter() {
    // Первая активация (или смена модели) строит буферы и вписывает квадрат.
    // Повторный вход сохраняет зум/пан — вид не сбрасывается (как камера в 3D).
    if (dirty_ || !built_) {
        rebuild(model_);
        reset_view();
    }
    panning_ = false;
}

void UvView::on_exit() {
    panning_ = false;
}

void UvView::on_model_loaded() {
    dirty_ = true;
    // Если развёртка уже показывалась — перестраиваем сразу (заголовок/кадр
    // должны соответствовать новой модели). Иначе построим при входе (on_enter).
    if (built_) {
        rebuild(model_);
        reset_view();
    }
}

// ---------------------------------------------------------------------------
// Буферы мешей
// ---------------------------------------------------------------------------

void UvView::clear_meshes() {
    for (auto& m : meshes_) {
        for (int g = 0; g < 3; ++g) {
            if (m.vbo[g]) glDeleteBuffers(1, &m.vbo[g]);
            if (m.vao[g]) glDeleteVertexArrays(1, &m.vao[g]);
            m.vbo[g] = m.vao[g] = 0;
            m.count[g] = 0;
        }
    }
    meshes_.clear();
}

void UvView::rebuild(const Model& model) {
    clear_meshes();
    meshes_.reserve(model.meshes.size());
    std::vector<glm::vec3> groups[3];   // 0=normal, 1=out, 2=flipped
    for (const Mesh& mesh : model.meshes) {
        groups[0].clear(); groups[1].clear(); groups[2].clear();
        build_uv_lines(mesh.uv, mesh.indices, groups[0], groups[1], groups[2]);

        UvMesh um;
        um.texture = mesh.texture;
        um.has_texture = mesh.has_texture;
        for (int g = 0; g < 3; ++g) {
            um.count[g] = static_cast<GLsizei>(groups[g].size());
            if (groups[g].empty()) continue;
            glGenVertexArrays(1, &um.vao[g]);
            glGenBuffers(1, &um.vbo[g]);
            glBindVertexArray(um.vao[g]);
            glBindBuffer(GL_ARRAY_BUFFER, um.vbo[g]);
            glBufferData(GL_ARRAY_BUFFER, groups[g].size() * sizeof(glm::vec3),
                         groups[g].data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
            glBindVertexArray(0);
        }
        meshes_.push_back(um);
    }
    if (current_ >= static_cast<int>(meshes_.size())) current_ = 0;
    built_ = true;
    dirty_ = false;
}

// ---------------------------------------------------------------------------
// Вид: проекция UV→экран
// ---------------------------------------------------------------------------

float UvView::scale(int fb_w, int fb_h) const {
    // Пикселей на единицу UV: квадрат [0,1] вписан по ограничивающей стороне
    // с процентом заполнения из конфига, умноженным на зум.
    const float fill = std::clamp(settings_.uv_fill_percent, 5.0f, 100.0f) / 100.0f;
    return static_cast<float>(std::min(fb_w, fb_h)) * fill * zoom_;
}

glm::mat4 UvView::projection(int fb_w, int fb_h) const {
    const float s = scale(fb_w, fb_h);
    const float hw = static_cast<float>(fb_w) / (2.0f * s);
    const float hh = static_cast<float>(fb_h) / (2.0f * s);
    // Центр вида center_ (UV) приходится на центр окна; v=0 снизу (как текстура).
    return glm::ortho(center_.x - hw, center_.x + hw,
                      center_.y - hh, center_.y + hh, -1.0f, 1.0f);
}

void UvView::reset_view() {
    zoom_ = 1.0f;
    center_ = glm::vec2(0.5f, 0.5f);
}

void UvView::switch_mesh(int dir) {
    const int n = static_cast<int>(meshes_.size());
    if (n <= 1) return;
    current_ = (current_ + dir + n) % n;   // циклически
}

std::string UvView::mesh_name(int i) const {
    if (i >= 0 && i < static_cast<int>(model_.meshes.size())) {
        const int node = model_.meshes[i].node;
        if (node >= 0 && node < static_cast<int>(model_.nodes.size()) &&
            !model_.nodes[node].name.empty()) {
            return model_.nodes[node].name;
        }
    }
    return "меш " + std::to_string(i + 1);
}

std::string UvView::title() const {
    if (meshes_.empty()) return "UV: нет мешей";
    return "UV: " + mesh_name(current_) +
           " [" + std::to_string(current_ + 1) + "/" + std::to_string(meshes_.size()) +
           "] — U: назад, Tab: меш, F: вписать";
}

// ---------------------------------------------------------------------------
// Отрисовка кадра
// ---------------------------------------------------------------------------

void UvView::draw(int fb_w, int fb_h) {
    glClearColor(settings_.uv_background.r, settings_.uv_background.g, settings_.uv_background.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (meshes_.empty()) return;   // модель без мешей — только фон

    // 2D-оверлей: без теста глубины и отсечения граней (линии/квад плоские).
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    const glm::mat4 proj = projection(fb_w, fb_h);
    const UvMesh& m = meshes_[current_];

    // Фон — текстура меша на квадрате [0,1]² (v=0 снизу, как в 3D).
    if (m.has_texture) {
        tex_shader_.use();
        tex_shader_.set_mat4("uMVP", proj);
        tex_shader_.set_int("uTex", 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m.texture);
        glBindVertexArray(quad_vao_);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
    }

    // Сетка UV-треугольников: три группы рёбер, каждая своим цветом.
    line_shader_.use();
    line_shader_.set_mat4("uView", glm::mat4(1.0f));
    line_shader_.set_mat4("uProj", proj);
    const glm::vec3 colors[3] = {
        settings_.uv_line_color, settings_.uv_out_color, settings_.uv_flipped_color
    };
    for (int g = 0; g < 3; ++g) {
        if (m.count[g] == 0) continue;
        line_shader_.set_vec3("uColor", colors[g]);
        glBindVertexArray(m.vao[g]);
        glDrawArrays(GL_LINES, 0, m.count[g]);
        glBindVertexArray(0);
    }

    // Восстанавливаем состояние GL для следующих кадров/сцен.
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// ---------------------------------------------------------------------------
// Ввод: свои инструменты сцены (Tab/колесо/СКМ-ПКМ/F)
// ---------------------------------------------------------------------------

void UvView::on_key(int key, int action, int mods) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_TAB) {
        switch_mesh((mods & GLFW_MOD_SHIFT) ? -1 : +1);
    }
    if (key == GLFW_KEY_F) reset_view();   // вписать/сброс квадрат [0,1]
}

void UvView::on_cursor(double x, double y, int fb_w, int fb_h) {
    const double dx = x - last_x_;
    const double dy = y - last_y_;
    last_x_ = x;
    last_y_ = y;
    if (panning_) {
        // Grab-стиль: содержимое следует за мышью. Центр вида смещается в UV.
        const float s = scale(fb_w, fb_h);
        center_.x -= static_cast<float>(dx) / s;
        center_.y += static_cast<float>(dy) / s;   // экран y вниз → UV y вверх
    }
}

void UvView::on_mouse_button(int button, int action, int mods,
                             double x, double y, int fb_w, int fb_h) {
    (void)mods; (void)fb_w; (void)fb_h;
    // Панорама — СКМ или ПКМ (как панорама в 3D-сцене). ЛКМ ничего не делает.
    if (button == GLFW_MOUSE_BUTTON_MIDDLE || button == GLFW_MOUSE_BUTTON_RIGHT) {
        if (action == GLFW_PRESS) {
            panning_ = true;
            last_x_ = x;
            last_y_ = y;
        } else if (action == GLFW_RELEASE) {
            panning_ = false;
        }
    }
}

void UvView::on_scroll(double yoff, double x, double y, int fb_w, int fb_h) {
    // Зум к курсору: UV-точка под курсором остаётся на месте при смене масштаба.
    const float s = scale(fb_w, fb_h);
    const float px = static_cast<float>(x - fb_w * 0.5);
    const float py = static_cast<float>(fb_h * 0.5 - y);   // GL y вверх
    const float u = center_.x + px / s;
    const float v = center_.y + py / s;

    const float factor = std::exp(static_cast<float>(yoff) * 0.2f);
    zoom_ = std::clamp(zoom_ * factor, 0.1f, 200.0f);

    const float s2 = scale(fb_w, fb_h);
    center_.x = u - px / s2;
    center_.y = v - py / s2;
}
