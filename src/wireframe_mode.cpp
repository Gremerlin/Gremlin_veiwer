#include "wireframe_mode.hpp"

void WireframeMode::init() {
    grid_.init();
    mesh_.init();
}

void WireframeMode::destroy() {
    grid_.destroy();
    mesh_.destroy();
}

void WireframeMode::draw(const FrameContext& ctx) {
    grid_.draw(ctx);
    mesh_.draw(ctx, /*lighting=*/false, GL_LINE);
}
