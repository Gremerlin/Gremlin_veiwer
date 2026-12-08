#pragma once

#include "render_mode.hpp"
#include "grid_pass.hpp"
#include "mesh_pass.hpp"

// Режим «Без света»: ровное альбедо/текстура модели без освещения —
// полезно для проверки текстур и цветов экспорта.
class UnlitMode : public IRenderMode {
public:
    void init() override;
    void destroy() override;
    void draw(const FrameContext& ctx) override;

private:
    GridPass grid_;
    MeshPass mesh_;
};
