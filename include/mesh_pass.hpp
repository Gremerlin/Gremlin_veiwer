#pragma once

#include "shader.hpp"

struct FrameContext;
class Model;

// ---------------------------------------------------------------------------
// MeshPass — техника forward-рендера мешей модели: один проход на всю модель,
// per-pixel свет (Blinn-Phong key+fill) или ровное альбедо, заливка или каркас.
//
// Владеет шейдером меша (kVertexShader + kFragmentShader). Параметры кадра
// берутся из FrameContext; режимы Свет/Каркас/Без света — тонкие обёртки
// над этой техникой с разными lighting/polygon_mode.
// ---------------------------------------------------------------------------
class MeshPass {
public:
    // Скомпилировать шейдер меша.
    void init();
    // Освободить шейдер.
    void destroy();

    // Отрисовать модель: lighting — свет вкл/выкл, polygon_mode — GL_FILL/GL_LINE.
    void draw(const FrameContext& ctx, bool lighting, GLenum polygon_mode);

private:
    Shader shader_;
};

// Per-mesh uniform-цикл (матрица нода, скиннинг, альбедо, текстура) и отрисовка
// активным шейдером. Общая для MeshPass и G-буфера SsaoPass: вершинный шейдер
// и имена per-mesh uniform'ов у них одинаковые.
void draw_meshes(const Model& model, const Shader& shader);
