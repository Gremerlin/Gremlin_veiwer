#pragma once

#include "render_mode.hpp"

#include <memory>
#include <unordered_map>

class OrbitCamera;
class Model;
class Grid;
struct Settings;

// ---------------------------------------------------------------------------
// Renderer — оркестратор кадра 3D-сцены: фон, матрицы камеры, выбор режима.
//
// Владеет режимами отображения (IRenderMode, по одному на запись реестра)
// и делегирует отрисовку активному (Settings::view_mode). Сам не знает,
// как рисовать модель: это дело режимов и их техник (MeshPass/GridPass/SsaoPass).
// Не знает ни об окне, ни о вводе, ни о UI. Гизмо и панель рисуются отдельно
// поверх сцены (у них свои шейдеры).
//
// Все визуальные параметры (свет, фон, сетка, объектив) берутся из Settings,
// поэтому их можно менять конфигом без перекомпиляции.
// ---------------------------------------------------------------------------
class Renderer {
public:
    // Создать и инициализировать все режимы из реестра. После создания GL-контекста.
    void init();
    // Освободить режимы и их GL-ресурсы.
    void destroy();

    // Один кадр сцены: очистка фона → активный режим (сетка/модель/AO).
    // fb_w/fb_h — размер фреймбуфера в пикселях.
    void draw_scene(const OrbitCamera& cam, const Model& model, const Grid& grid,
                    const Settings& s, int fb_w, int fb_h);

private:
    // Режимы по ViewMode; создаются один раз в init.
    std::unordered_map<ViewMode, std::unique_ptr<IRenderMode>> modes_;
};
