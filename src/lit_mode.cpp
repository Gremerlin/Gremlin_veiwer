#include "lit_mode.hpp"

void LitMode::init() {
    grid_.init();
    mesh_.init();
}

void LitMode::destroy() {
    grid_.destroy();
    mesh_.destroy();
}

void LitMode::draw(const FrameContext& ctx) {
    grid_.draw(ctx);
    mesh_.draw(ctx, /*lighting=*/true, GL_FILL);
}
