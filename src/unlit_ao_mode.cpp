#include "unlit_ao_mode.hpp"

void UnlitAoMode::init() {
    ssao_.init();
    grid_.init();
}

void UnlitAoMode::destroy() {
    ssao_.destroy();
    grid_.destroy();
}

void UnlitAoMode::draw(const FrameContext& ctx) {
    ssao_.draw(ctx);
    grid_.draw(ctx);
}
