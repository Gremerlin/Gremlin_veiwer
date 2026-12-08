#include "grid_pass.hpp"

#include "grid.hpp"
#include "render_mode.hpp"
#include "shader_sources.hpp"

void GridPass::init() {
    shader_ = Shader(kLineVertexShader, kLineFragmentShader);
}

void GridPass::destroy() {
    if (shader_.id) glDeleteProgram(shader_.id);
    shader_.id = 0;
}

void GridPass::draw(const FrameContext& ctx) {
    if (!ctx.s.show_grid) return;
    shader_.use();
    shader_.set_mat4("uView", ctx.view);
    shader_.set_mat4("uProj", ctx.proj);
    shader_.set_vec3("uColor", ctx.s.grid_color);
    glDisable(GL_CULL_FACE);
    ctx.grid.draw();
    glEnable(GL_CULL_FACE);
}
