#include "renderer.hpp"
#include "camera.hpp"
#include "grid.hpp"
#include "model.hpp"
#include "settings.hpp"
#include "shader_sources.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

void Renderer::init() {
    mesh_shader_ = Shader(kVertexShader, kFragmentShader);
    line_shader_ = Shader(kLineVertexShader, kLineFragmentShader);
}

void Renderer::draw_scene(const OrbitCamera& cam, const Model& model, const Grid& grid,
                          const Settings& s, int fb_w, int fb_h) {
    glClearColor(s.background.r, s.background.g, s.background.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const float aspect = static_cast<float>(fb_w) / static_cast<float>(fb_h);
    // Объектив как в Blender: сенсор 36 мм, фокусное расстояние в мм.
    // Вертикальный угол обзора зависит от аспекта окна.
    const float fov_y = 2.0f * std::atan((36.0f / aspect) / (2.0f * s.focal_mm));
    const glm::mat4 proj = glm::perspective(fov_y, aspect, 0.01f, cam.max_distance * 4.0f);
    const glm::mat4 view = cam.view();

    // --- Сетка (линии, без отсечения граней — линии не имеют «лица») ---
    if (s.show_grid) {
        line_shader_.use();
        line_shader_.set_mat4("uView", view);
        line_shader_.set_mat4("uProj", proj);
        line_shader_.set_vec3("uColor", s.grid_color);
        glDisable(GL_CULL_FACE);
        grid.draw();
        glEnable(GL_CULL_FACE);
    }

    // --- Меши модели ---
    glPolygonMode(GL_FRONT_AND_BACK, s.wireframe ? GL_LINE : GL_FILL);
    mesh_shader_.use();
    mesh_shader_.set_mat4("uView", view);
    mesh_shader_.set_mat4("uProj", proj);
    mesh_shader_.set_vec3("uCamPos", cam.position());
    mesh_shader_.set_vec3("uLightDir", s.key_dir);
    mesh_shader_.set_vec3("uFillDir", s.fill_dir);
    mesh_shader_.set_float("uFillIntensity", s.fill_intensity);
    mesh_shader_.set_float("uAmbient", s.ambient);
    mesh_shader_.set_float("uSpecular", s.specular);
    mesh_shader_.set_float("uShininess", s.shininess);
    mesh_shader_.set_int("uTex", 0);
    // В каркасе свет отключаем — линии должны быть равномерного цвета.
    mesh_shader_.set_int("uUseLighting", s.wireframe ? 0 : 1);

    for (const auto& mesh : model.meshes) {
        // Матрица модели — на каждый меш: глобальная матрица его нода
        // (для скинованных — единичная, деформация в палитре костей).
        mesh_shader_.set_mat4("uModel", model.mesh_transform(mesh));
        mesh_shader_.set_int("uSkinned", mesh.skinned ? 1 : 0);
        if (mesh.skinned && !mesh.bone_palette.empty()) {
            // Палитра костей этого меша — в uniform-массив uBones[0..N).
            const int count = std::min(static_cast<int>(mesh.bone_palette.size()), kMaxBones);
            mesh_shader_.set_mat4_array("uBones[0]", mesh.bone_palette.data(), count);
        }
        mesh_shader_.set_vec3("uAlbedo", mesh.albedo);
        mesh_shader_.set_int("uHasTex", mesh.has_texture ? 1 : 0);
        mesh.draw();
    }
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}