#include "renderer.hpp"
#include "camera.hpp"
#include "grid.hpp"
#include "model.hpp"
#include "settings.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

void Renderer::init() {
    for (const auto& info : render_mode_registry()) {
        auto mode = create_render_mode(info.id);
        mode->init();
        modes_.emplace(info.id, std::move(mode));
    }
}

void Renderer::destroy() {
    for (auto& [id, mode] : modes_) mode->destroy();
    modes_.clear();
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

    const FrameContext ctx{model, grid, s, proj, cam.view(), cam.position(), fb_w, fb_h};
    const auto it = modes_.find(s.view_mode);
    if (it != modes_.end()) it->second->draw(ctx);
}
