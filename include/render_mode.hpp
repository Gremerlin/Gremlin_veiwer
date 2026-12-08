#pragma once

#include "settings.hpp"

#include <glm/glm.hpp>

#include <memory>
#include <vector>

class Model;
class Grid;

// ---------------------------------------------------------------------------
// IRenderMode — шов режима отображения модели (Свет / Каркас / Без света / AO).
//
// Режим — самостоятельная сущность: владеет своими техниками (MeshPass,
// GridPass, SsaoPass) и рисует кадр сцены целиком. Renderer лишь считает
// матрицы камеры и делегирует активному режиму.
//
// Новый режим добавляется без правки существующих: значение ViewMode +
// запись в реестре + case в фабрике + своя пара .hpp/.cpp. Выпадающий
// список панели строится из реестра и подхватывает новый режим автоматически.
// ---------------------------------------------------------------------------

// Данные кадра, общие для всех режимов: что рисовать и откуда смотреть.
struct FrameContext {
    const Model& model;
    const Grid& grid;
    const Settings& s;
    glm::mat4 proj{1.0f};      // проекция (объектив 36 мм, считает Renderer)
    glm::mat4 view{1.0f};      // вид камеры (жёсткий lookAt)
    glm::vec3 cam_pos{0.0f};   // мировая позиция камеры
    int fb_w = 0;              // размер фреймбуфера, px
    int fb_h = 0;
};

class IRenderMode {
public:
    virtual ~IRenderMode() = default;

    // Создать GL-ресурсы (шейдеры, FBO). Вызывать после создания контекста.
    virtual void init() = 0;
    // Освободить GL-ресурсы.
    virtual void destroy() = 0;
    // Один кадр сцены в ТЕКУЩИЙ фреймбуфер (фон уже очищен Renderer'ом).
    virtual void draw(const FrameContext& ctx) = 0;
};

// Описание режима для реестра: id + подпись выпадающего списка (кириллица).
struct RenderModeInfo {
    ViewMode id;
    const char* label;
};

// Единый список режимов в порядке enum — источник пунктов выпадашки.
const std::vector<RenderModeInfo>& render_mode_registry();

// Фабрика режима (паттерн create_panel). Неизвестный id — nullptr.
std::unique_ptr<IRenderMode> create_render_mode(ViewMode mode);
