#include "mesh_pass.hpp"

#include "model.hpp"
#include "render_mode.hpp"
#include "shader_sources.hpp"

#include <algorithm>

void MeshPass::init() {
    shader_ = Shader(kVertexShader, kFragmentShader);
}

void MeshPass::destroy() {
    if (shader_.id) glDeleteProgram(shader_.id);
    shader_.id = 0;
}

void MeshPass::draw(const FrameContext& ctx, bool lighting, GLenum polygon_mode) {
    const Settings& s = ctx.s;
    glPolygonMode(GL_FRONT_AND_BACK, polygon_mode);
    shader_.use();
    shader_.set_mat4("uView", ctx.view);
    shader_.set_mat4("uProj", ctx.proj);
    shader_.set_vec3("uCamPos", ctx.cam_pos);
    shader_.set_vec3("uLightDir", s.key_dir);
    shader_.set_vec3("uFillDir", s.fill_dir);
    shader_.set_float("uFillIntensity", s.fill_intensity);
    shader_.set_float("uAmbient", s.ambient);
    shader_.set_float("uSpecular", s.specular);
    shader_.set_float("uShininess", s.shininess);
    shader_.set_int("uTex", 0);
    // Без света (каркас/unlit) фрагментный шейдер выдаёт ровное альбедо.
    shader_.set_int("uUseLighting", lighting ? 1 : 0);
    draw_meshes(ctx.model, shader_);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void draw_meshes(const Model& model, const Shader& shader) {
    for (const auto& mesh : model.meshes) {
        // Матрица модели — на каждый меш: глобальная матрица его нода
        // (для скинованных — единичная, деформация в палитре костей).
        shader.set_mat4("uModel", model.mesh_transform(mesh));
        shader.set_int("uSkinned", mesh.skinned ? 1 : 0);
        if (mesh.skinned && !mesh.bone_palette.empty()) {
            // Палитра костей этого меша — в uniform-массив uBones[0..N).
            const int count = std::min(static_cast<int>(mesh.bone_palette.size()), kMaxBones);
            shader.set_mat4_array("uBones[0]", mesh.bone_palette.data(), count);
        }
        shader.set_vec3("uAlbedo", mesh.albedo);
        shader.set_int("uHasTex", mesh.has_texture ? 1 : 0);
        mesh.draw();
    }
}
