#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "camera.hpp"
#include "gizmo.hpp"
#include "grid.hpp"
#include "model.hpp"
#include "renderer.hpp"
#include "settings.hpp"
#include "ui_panel.hpp"

#include <memory>
#include <string>

// ---------------------------------------------------------------------------
// Application — «дирижёр» просмотрщика: окно, главный цикл, ввод, состояние.
//
// Владеет всеми модулями (камера, модель, сетка, рендерер, гизмо, панель)
// и связывает их: события GLFW → панель/UI → навигация камеры → отрисовка.
// Глобальных переменных нет: указатель на экземпляр хранится в GLFW
// (glfwSetWindowUserPointer), статические колбэки достаёт его оттуда.
//
// Правила просмотрщика, зашитые здесь:
//   - загрузка модели НЕ меняет камеру и сетку (единый вход load_model);
//   - сетка фиксированного размера из конфига;
//   - вписывание камеры — только при старте (fit_on_start) и по F/R.
//
// Точки расширения: панель — через интерфейс UiPanel (реализации GlPanel
// и ImGuiPanel, выбор ключом panel.backend в конфиге); файл-менеджер/каталог
// в будущем вызывает load_model.
// ---------------------------------------------------------------------------
class Application {
public:
    // Полный жизненный цикл: init → цикл кадров → очистка. Возвращает код
    // выхода для main(). argc/argv: необязательный путь к модели.
    int run(int argc, char** argv);

private:
    // Плавный снап к виду грани гизмо (~0.3 с, smoothstep).
    struct ViewAnim {
        bool active = false;
        double t0 = 0.0;
        float from_yaw = 0.0f, from_pitch = 0.0f;
        float to_yaw = 0.0f, to_pitch = 0.0f;
    };

    // --- этапы жизненного цикла ---
    bool init_window();                       // GLFW + OpenGL-контекст + glad
    void init_modules();                      // шейдеры, гизмо, панель (выбор по конфигу), курсоры
    void init_scene(int argc, char** argv);   // стартовая модель, камера, сетка (конфиг уже прочитан)
    void frame();                             // один кадр: события ввода → анимация → рендер
    void shutdown();                          // освобождение ресурсов в порядке создания

    // --- логика ---
    // Единая точка загрузки модели (drag-and-drop, конфиг, будущий файл-менеджер).
    // Камеру и сетку не трогает. false = файл не открылся.
    bool load_model(const std::string& file);
    void set_title(const std::string& path);
    void start_view_anim(int face);           // запуск снапа к виду грани
    void update_view_anim();                  // шаг анимации снапа
    void frame_model();                       // F: вписать модель, СОХРАНЯЯ поворот камеры
    void reset_camera();                      // R: дефолтный вид + вписывание (полный сброс)

    // --- обработчики ввода (вызываются из статических колбэков GLFW) ---
    void on_framebuffer_size(int w, int h);
    void on_cursor(double x, double y);
    void on_mouse_button(int button, int action, int mods);
    void on_scroll(double yoff);
    void on_key(int key, int action);
    void on_drop(const char* path);

    // --- статические колбэки GLFW: достаём Application* из user pointer ---
    static void framebuffer_size_cb(GLFWwindow* w, int width, int height);
    static void cursor_pos_cb(GLFWwindow* w, double x, double y);
    static void mouse_button_cb(GLFWwindow* w, int button, int action, int mods);
    static void scroll_cb(GLFWwindow* w, double xoff, double yoff);
    static void key_cb(GLFWwindow* w, int key, int scancode, int action, int mods);
    static void drop_cb(GLFWwindow* w, int count, const char** paths);

    // --- состояние ---
    GLFWwindow* window_ = nullptr;
    Settings settings_;          // все настраиваемые параметры (конфиг + ползунки)
    OrbitCamera camera_;
    Model model_;
    Grid grid_;
    Renderer renderer_;
    ViewGizmo gizmo_;
    // Реализация панели выбирается в init_modules ключом panel.backend
    // из конфига: "imgui" — ImGuiPanel (Dear ImGui), "gl" — GlPanel.
    std::unique_ptr<UiPanel> panel_;
    ViewAnim anim_;
    std::string config_dir_;     // папка конфиг-файла (для default_model)

    GLFWcursor* cursor_arrow_ = nullptr;
    GLFWcursor* cursor_hand_ = nullptr;

    // Состояние ввода: какая кнопка/режим активны прямо сейчас.
    bool rotating_ = false;      // ЛКМ: вращение вида
    bool panning_ = false;       // ПКМ / Shift+ЛКМ: панорама
    bool gizmo_drag_ = false;    // ЛКМ на гизмо: вращение за кубик
    bool gizmo_moved_ = false;   // кубик сдвинулся > 4 px (drag, а не клик)
    int gizmo_face_ = -1;        // грань под нажатием
    double gizmo_press_x_ = 0.0, gizmo_press_y_ = 0.0;
    double last_x_ = 0.0, last_y_ = 0.0;  // прошлая позиция курсора (для dx/dy)

    int width_ = 1280, height_ = 720;     // размер фреймбуфера, px
    std::string pending_file_;            // отложенная загрузка из drop-колбэка
    double last_frame_time_ = 0.0;        // время прошлого кадра (dt для анимаций)
};