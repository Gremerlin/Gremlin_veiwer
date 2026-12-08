#include "render_mode.hpp"

#include "lit_mode.hpp"
#include "unlit_mode.hpp"
#include "unlit_ao_mode.hpp"
#include "wireframe_mode.hpp"

const std::vector<RenderModeInfo>& render_mode_registry() {
    // Порядок = порядок ViewMode; подписи — пункты выпадашки ImGuiPanel.
    static const std::vector<RenderModeInfo> registry = {
        {ViewMode::Lit, "Свет"},
        {ViewMode::Wireframe, "Каркас"},
        {ViewMode::Unlit, "Без света"},
        {ViewMode::UnlitAo, "Без света + AO"},
    };
    return registry;
}

std::unique_ptr<IRenderMode> create_render_mode(ViewMode mode) {
    switch (mode) {
        case ViewMode::Lit: return std::make_unique<LitMode>();
        case ViewMode::Wireframe: return std::make_unique<WireframeMode>();
        case ViewMode::Unlit: return std::make_unique<UnlitMode>();
        case ViewMode::UnlitAo: return std::make_unique<UnlitAoMode>();
    }
    return nullptr;
}
