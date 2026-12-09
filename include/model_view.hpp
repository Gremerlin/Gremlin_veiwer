#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "camera.hpp"
#include "desktop_integration.hpp"
#include "gizmo.hpp"
#include "grid.hpp"
#include "model.hpp"
#include "renderer.hpp"
#include "scene_view.hpp"
#include "settings.hpp"
#include "ui_panel.hpp"

#include <memory>
#include <string>

// ---------------------------------------------------------------------------
// ModelView — СЦЕНА 3D-вида модели (реализация ISceneView).
//
// Владеет своими инструментами 3D-сцены и собирает модули отрисовки:
//   OrbitCamera — орбитальная камера (Z-up, объектив в мм как в Blender);
//   Grid        — фиксированный «пол»-сетка;
//   Renderer    — модуль отрисовки модели (фон, сетка, меши, свет, скиннинг);
//   ViewGizmo   — навигационный куб (клик-снап к виду, drag-вращение);
//   UiPanel     — панель управления (FILL/LENS + анимации), создаётся
//                 фабрикой create_panel по конфигу; сцена владеет ею и сама
//                 фильтрует её ввод (панель показывает состояние ядра —
//                 Settings и AnimationPlayer).
//
// Ссылается на общие данные ядра: Model& (модель-данные) и Settings& (вид).
// Доступ НЕконстантный — сцена не чистый зритель: пробел переключает
// model_.player (toggle_play), панель получает &model_.player для контролов
// анимаций, клавиши G/W меняют settings_.show_grid/view_mode, ползунки панели
// пишут в Settings. Геометрию модели сцена при этом только читает (Renderer
// принимает const Model&). Чистый зритель — UvView: у него const-ссылки.
// Окно (GLFWwindow*) нужно для формы курсора и бэкенда ImGui панели.
//
// Поведение полностью сохраняет прежнюю 3D-сцену просмотрщика: навигация
// grab-стилем, гизмо, вписывание F (поворот сохраняется) / R (полный сброс),
// сетка G, каркас W, анимации пробел. Загрузка модели сразу вписывает её
// в окно как по F (поворот камеры сохраняется).
// Состояние камеры сохраняется между переключениями сцен (U туда-обратно).
// ---------------------------------------------------------------------------
class ModelView : public ISceneView {
public:
    // model/settings — общие данные ядра (не владеет); доступ неконстантный:
    // сцена пишет состояние проигрывания (player) и настройки вида (G/W, панель).
    // window — окно GLFW.
    ModelView(Model& model, Settings& settings, GLFWwindow* window);

    void init(int fb_w, int fb_h) override;
    void destroy() override;
    void on_enter() override;
    void on_exit() override;
    void on_model_loaded() override;   // вписывание как по F (поворот сохраняется)
    void draw(int fb_w, int fb_h) override;
    void on_key(int key, int action, int mods) override;
    void on_cursor(double x, double y, int fb_w, int fb_h) override;
    void on_mouse_button(int button, int action, int mods,
                         double x, double y, int fb_w, int fb_h) override;
    void on_scroll(double yoff, double x, double y, int fb_w, int fb_h) override;
    std::string title() const override;   // 3D-вид ничего не добавляет
    bool ui_wants_keyboard() const override;   // панель удерживает клавиатуру (диалог)

private:
    // Плавный снап к виду грани гизмо (~0.3 с, smoothstep).
    struct ViewAnim {
        bool active = false;
        double t0 = 0.0;
        float from_yaw = 0.0f, from_pitch = 0.0f;
        float to_yaw = 0.0f, to_pitch = 0.0f;
    };

    void start_view_anim(int face);   // запуск снапа к виду грани
    void update_view_anim();          // шаг анимации снапа
    void frame_model();               // F: вписать, СОХРАНЯЯ поворот камеры
    void reset_camera();              // R: дефолтный вид + вписывание
    void reset_input();               // отпустить режимы ввода (enter/exit)

    // Общие данные ядра (ссылки, не владеет).
    Model& model_;
    Settings& settings_;
    GLFWwindow* window_;

    // Инструменты 3D-сцены.
    OrbitCamera camera_;
    Grid grid_;
    Renderer renderer_;
    ViewGizmo gizmo_;
    std::unique_ptr<UiPanel> panel_;   // backend выбирает фабрика по конфигу
    // Регистрация ассоциаций файлов: сцена владеет, панель вызывает через bind.
    std::unique_ptr<IDesktopIntegration> desktop_;
    ViewAnim anim_;

    GLFWcursor* cursor_arrow_ = nullptr;
    GLFWcursor* cursor_hand_ = nullptr;

    // Состояние ввода: какая кнопка/режим активны прямо сейчас.
    bool rotating_ = false;      // ЛКМ: вращение вида
    bool panning_ = false;       // ПКМ / Shift+ЛКМ: панорама
    bool gizmo_drag_ = false;    // ЛКМ на гизмо: вращение за кубик
    bool gizmo_moved_ = false;   // кубик сдвинулся > 4 px (drag, а не клик)
    int gizmo_face_ = -1;        // грань под нажатием
    double gizmo_press_x_ = 0.0, gizmo_press_y_ = 0.0;
    double last_x_ = 0.0, last_y_ = 0.0;  // прошлая позиция курсора (dx/dy)

    // Размер фреймбуфера прошлого кадра (для aspect в frame_model/reset_camera
    // из on_key, где размера нет). Обновляется в draw().
    int fb_w_ = 1280, fb_h_ = 720;
};
