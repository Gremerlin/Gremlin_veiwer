#pragma once

#include "shader.hpp"

#include <glm/glm.hpp>

#include <array>

struct FrameContext;

// ---------------------------------------------------------------------------
// SsaoPass — техника экранного затенения (SSAO) для режима «Без света + AO».
//
// Цепочка за один draw():
//   1) G-буфер модели в свой не-MSAA FBO: альбедо (RGBA8) + view-нормали
//      (RGBA16F) + глубина-ТЕКСТУРА (DEPTH_COMPONENT24) — MRT, вершинный
//      шейдер общий с forward-проходом (скиннинг работает);
//   2) SSAO: полусферные выборки, позиция из глубины обратной проекцией;
//   3) box-blur 4x4 под тайл шума;
//   4) композит альбедо × AO в РАНЕЕ привязанный фреймбуфер вызывающей
//      стороны с записью gl_FragDepth (восстановление глубины сцены).
//
// Kernel и шум — фиксированный seed (детерминированные тесты). Текстуры
// пересоздаются при смене размера кадра. В этом режиме MSAA не работает.
// ---------------------------------------------------------------------------
class SsaoPass {
public:
    // Шейдеры, kernel/шум, пустой VAO для полноэкранного треугольника.
    void init();
    // Освободить все GL-ресурсы.
    void destroy();

    // Полная цепочка AO; результат — в текущем (до вызова) фреймбуфере.
    void draw(const FrameContext& ctx);

private:
    // (Пере)создать текстуры и FBO под размер кадра.
    void ensure_size(int w, int h);
    // Освободить текстуры/FBO размера (при resize и destroy).
    void release_targets();
    // Полноэкранный треугольник активным шейдером.
    void fullscreen_tri();

    Shader gbuffer_shader_;    // kVertexShader + kGBufferFS
    Shader ssao_shader_;       // kFullscreenVS + kSsaoFS
    Shader blur_shader_;       // kFullscreenVS + kBlurFS
    Shader composite_shader_;  // kFullscreenVS + kCompositeFS

    GLuint gbuf_fbo_ = 0;      // MRT: альбедо + нормали + глубина
    GLuint albedo_tex_ = 0;
    GLuint normal_tex_ = 0;
    GLuint depth_tex_ = 0;
    GLuint ao_fbo_ = 0;        // сырая окклюзия (R8)
    GLuint ao_tex_ = 0;
    GLuint blur_fbo_ = 0;      // размытая окклюзия (R8)
    GLuint blur_tex_ = 0;
    GLuint noise_tex_ = 0;     // тайл случайных поворотов 4x4
    GLuint quad_vao_ = 0;      // пустой VAO (core profile требует bound VAO)

    std::array<glm::vec3, 64> kernel_{};  // полусферные выборки (фикс. seed)
    int w_ = 0, h_ = 0;                   // текущий размер текстур
};
