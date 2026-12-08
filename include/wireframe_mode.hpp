#pragma once

#include "render_mode.hpp"
#include "grid_pass.hpp"
#include "mesh_pass.hpp"

// Режим «Каркас»: чистая 3D-сетка модели — рёбра треугольников равномерным
// цветом альбедо, без света и заливки (glPolygonMode = GL_LINE).
class WireframeMode : public IRenderMode {
public:
    void init() override;
    void destroy() override;
    void draw(const FrameContext& ctx) override;

private:
    GridPass grid_;
    MeshPass mesh_;
};
