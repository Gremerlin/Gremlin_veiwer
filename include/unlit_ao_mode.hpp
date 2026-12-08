#pragma once

#include "render_mode.hpp"
#include "grid_pass.hpp"
#include "ssao.hpp"

// Режим «Без света + AO»: ровное альбедо модели, умноженное на экранную
// окклюзию (SSAO). Сетка рисуется ПОСЛЕ композита — глубина сцены уже
// восстановлена, скрытые моделью линии отсекаются. AO только по модели.
class UnlitAoMode : public IRenderMode {
public:
    void init() override;
    void destroy() override;
    void draw(const FrameContext& ctx) override;

private:
    SsaoPass ssao_;
    GridPass grid_;
};
