#pragma once

#include <glm/glm.hpp>

#include <string>

// Режим отображения модели. Каждый режим — отдельная сущность за швом
// IRenderMode (render_mode.hpp); выпадающий список панели строится из реестра.
enum class ViewMode { Lit = 0, Wireframe, Unlit, UnlitAo };

// Разбор строки ключа scene.view_mode; неизвестное значение — дефолт.
inline ViewMode view_mode_from_string(const std::string& v, ViewMode def) {
    if (v == "lit") return ViewMode::Lit;
    if (v == "wireframe") return ViewMode::Wireframe;
    if (v == "unlit") return ViewMode::Unlit;
    if (v == "unlit_ao") return ViewMode::UnlitAo;
    return def;
}

// Строковое имя режима для конфига (обратно view_mode_from_string).
inline const char* view_mode_to_string(ViewMode m) {
    switch (m) {
        case ViewMode::Lit: return "lit";
        case ViewMode::Wireframe: return "wireframe";
        case ViewMode::Unlit: return "unlit";
        case ViewMode::UnlitAo: return "unlit_ao";
    }
    return "lit";
}

// ---------------------------------------------------------------------------
// Settings — все настраиваемые параметры просмотрщика в одной структуре.
//
// Единый источник правды: значения по умолчанию равны историческим
// константам кода, конфиг (config/viewer.ini) переопределяет их при старте,
// ползунки панели меняют fill_intensity/focal_mm прямо во время работы.
//
// Структура — просто данные (plain data): никаких методов и OpenGL.
// Секции в комментариях соответствуют секциям INI-файла.
// ---------------------------------------------------------------------------
struct Settings {
    // [camera] — стартовое положение камеры и объектив
    bool fit_on_start = true;        // true: вписать модель при старте; false: взять числа ниже
    float cam_distance = 16.0f;      // расстояние до точки интереса (если fit_on_start=false)
    float cam_yaw = -45.0f;          // азимут, градусы (дефолт — вид как в Blender)
    float cam_pitch = 20.0f;         // подъём, градусы
    glm::vec3 cam_target{0.0f, 0.0f, 0.0f};  // точка интереса
    float focal_mm = 50.0f;          // фокусное расстояние объектива (сенсор 36 мм, как Blender)
    // Сколько процентов окна занимает модель при вписывании (F/R/старт):
    // по ограничивающей стороне, с учётом пропорций окна. 90 = почти вплотную.
    float fit_percent = 90.0f;

    // [light] — освещение сцены
    glm::vec3 key_dir{-0.35f, -0.4f, -0.8f};   // направление ключевого света (куда светит)
    glm::vec3 fill_dir{0.6f, 0.5f, -0.35f};    // направление заполняющего света
    float fill_intensity = 0.35f;    // интенсивность заполняющего (ползунок FILL)
    float ambient = 0.18f;           // постоянная подсветка (чтобы тени не были чёрными)
    float specular = 0.35f;          // сила блика
    float shininess = 48.0f;         // «резкость» блика (больше = меньше пятно)

    // [scene] — фон, сетка, режимы
    glm::vec3 background{0.11f, 0.12f, 0.14f};  // цвет фона (0..1)
    float grid_size = 10.0f;         // половина стороны сетки (фиксированная!)
    int grid_divisions = 20;         // число делений сетки по каждой оси
    glm::vec3 grid_color{0.28f, 0.30f, 0.34f};  // цвет линий сетки
    bool show_grid = true;           // показывать сетку (клавиша G)
    bool show_stats = false;         // оверлей статистики модели (клавиша I / кнопка панели)
    ViewMode view_mode = ViewMode::Lit;  // режим вида (выпадашка панели; W: Lit↔Wireframe)

    // [ssao] — экранное затенение (режим «Без света + AO»)
    float ssao_radius = 0.5f;        // радиус выборки в мировых единицах
    float ssao_bias = 0.025f;        // отступ по глубине (против самозатенения)
    float ssao_intensity = 1.0f;     // сила AO: 0 — выключен, 1 — полностью
    int ssao_samples = 32;           // число выборок полусферы (1..64)

    // [model] — модель по умолчанию
    // Относительный путь (от папки конфига) или абсолютный. Пусто = гоблин.
    // Приоритет: аргумент запуска > default_model > процедурный гоблин.
    std::string default_model;

    // [animation] — проигрывание анимаций модели (FBX/GLB)
    bool anim_autoplay = true;       // автоматически играть при загрузке модели с клипами
    float anim_speed = 1.0f;         // множитель скорости проигрывания
    bool anim_loop = true;           // зацикливать клип

    // [gizmo] — навигационный куб
    int gizmo_size = 110;            // сторона квадрата гизмо, px
    int gizmo_margin = 12;           // отступ от правого края
    int gizmo_top_margin = 48;       // отступ сверху (под панелью)

    // [panel] — панель управления (общие параметры для обеих реализаций)
    // Какой реализацией рисовать интерфейс (выбор в Application::init_modules):
    //   "imgui" — Dear ImGui (ImGuiPanel): кириллица, стандартные виджеты;
    //   "gl"    — старая самописная панель (GlPanel): шрифт 5x7, латиница.
    std::string panel_backend = "imgui";
    int bar_height = 36;             // высота полосы, px
    float fill_min = 0.0f;           // диапазон ползунка FILL
    float fill_max = 2.0f;
    float lens_min = 12.0f;          // диапазон ползунка LENS, мм
    float lens_max = 200.0f;
    int anim_bar_height = 36;        // высота НИЖНЕЙ панели анимаций, px

    // [imgui] — оформление Dear ImGui (только при panel_backend = "imgui")
    // TTF-шрифт с кириллицей. Если файла нет — встроенный шрифт ImGui
    // (латиница), о чём программа предупреждает в консоль.
    std::string imgui_font_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
    float imgui_font_size = 16.0f;   // размер шрифта, px

    // [uv] — сцена UV-развёртки (клавиша U): фон, цвета сетки и подсветки
    // проблем, процент заполнения окна квадратом развёртки [0,1].
    glm::vec3 uv_background{0.08f, 0.08f, 0.09f};      // фон сцены развёртки
    glm::vec3 uv_line_color{0.85f, 0.85f, 0.85f};      // обычные рёбра UV-треугольников
    glm::vec3 uv_out_color{0.91f, 0.26f, 0.35f};       // UV вне [0,1] (красный Blender)
    glm::vec3 uv_flipped_color{1.0f, 0.55f, 0.1f};     // вывернутые/вырожденные (оранжевый)
    float uv_fill_percent = 90.0f;   // сколько % окна занимает квадрат [0,1] (по ограничивающей стороне)
};