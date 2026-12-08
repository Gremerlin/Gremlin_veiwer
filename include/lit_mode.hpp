#pragma once

#include "render_mode.hpp"
#include "grid_pass.hpp"
#include "mesh_pass.hpp"

// Режим «Свет»: сетка → модель с per-pixel освещением (Blinn-Phong key+fill).
// Дефолтный режим просмотрщика.
class LitMode : public IRenderMode {
public:
    void init() override;
    void destroy() override;
    void draw(const FrameContext& ctx) override;

private:
    GridPass grid_;
    MeshPass mesh_;
};
