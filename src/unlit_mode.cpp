#include "unlit_mode.hpp"

void UnlitMode::init() {
    grid_.init();
    mesh_.init();
}

void UnlitMode::destroy() {
    grid_.destroy();
    mesh_.destroy();
}

void UnlitMode::draw(const FrameContext& ctx) {
    grid_.draw(ctx);
    mesh_.draw(ctx, /*lighting=*/false, GL_FILL);
}
