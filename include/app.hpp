#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "model.hpp"
#include "scene_view.hpp"
#include "settings.hpp"

#include <memory>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Application — МЕНЕДЖЕР СЦЕН просмотрщика: окно, главный цикл, конфиг,
// общая модель-данные и реестр сцен-режимов (ISceneView).
//
// Ядро НЕ рисует сцены и не владеет их инструментами. Оно:
//   - читает конфиг в Settings («как сценам выглядеть») и владеет Model;
//   - регистрирует сцены (init_modules — единственное место регистрации);
//   - переключает активную сцену (U — циклически по реестру, O — файл-менеджер);
//   - передаёт активной сцене события ввода и кадр;
//   - владеет глобальными клавишами (U — цикл сцен, O — файл-менеджер,
//     Esc — выход), заголовком окна, загрузкой модели (единая точка
//     load_model) и шагом анимаций модели (общие данные).
//
// Сцены (ModelView — 3D-вид, UvView — UV-развёртка) собираются из модулей
// отрисовки и владеют своими инструментами, включая панель UI (через фабрику
// create_panel по конфигу). Новая сцена = наследник ISceneView + строка
// регистрации здесь; ядро и остальные сцены не меняются.
//
// Правила просмотрщика, зашитые здесь:
//   - загрузка модели уведомляет сцены on_model_loaded (3D-сцена сразу
//     вписывает модель в окно как по F, поворот камеры сохраняется);
//   - глобальные клавиши ядра перехватываются до передачи сцене.
//
// Глобальных переменных нет: указатель на экземпляр хранится в GLFW
// (glfwSetWindowUserPointer), статические колбэки достают его оттуда.
// ---------------------------------------------------------------------------
class Application {
public:
    // Полный жизненный цикл: init → цикл кадров → очистка. Возвращает код
    // выхода для main(). argc/argv: необязательный путь к модели.
    int run(int argc, char** argv);

private:
    // --- этапы жизненного цикла ---
    bool init_window();                       // GLFW + OpenGL-контекст + glad
    void init_scene(int argc, char** argv);   // стартовая модель + заголовок
    void init_modules();                      // регистрация сцен, их init/enter
    void frame();                             // один кадр: ввод → анимация → сцена
    void shutdown();                          // освобождение ресурсов

    // --- логика ---
    // Единая точка загрузки модели (drag-and-drop, конфиг, будущий файл-менеджер).
    // Уведомляет сцены on_model_loaded (3D — вписывание как по F). false = не открылся.
    bool load_model(const std::string& file);
    void set_title(const std::string& base);  // базовая часть заголовка (путь)
    void update_title();                      // база + title() активной сцены
    void switch_scene();                      // U: следующая сцена по реестру
    void set_active_scene(size_t i);          // переключение на сцену i (exit/enter/курсор)
    void toggle_file_manager();               // O: файл-менеджер ↔ предыдущая сцена

    // --- обработчики ввода (вызываются из статических колбэков GLFW) ---
    void on_framebuffer_size(int w, int h);
    void on_cursor(double x, double y);
    void on_mouse_button(int button, int action, int mods);
    void on_scroll(double yoff);
    void on_key(int key, int action, int mods);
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
    Model model_;                // общая модель-данные (сцены ссылаются на неё)

    // Реестр сцен-режимов; active_ — индекс показываемой. Заполняется в
    // init_modules (единственное место, знающее конкретные типы сцен).
    std::vector<std::unique_ptr<ISceneView>> scenes_;
    size_t active_ = 0;
    size_t file_manager_index_ = 0;  // индекс сцены-файл-менеджера (клавиша O)
    size_t prev_scene_ = 0;          // откуда пришли (O возвращает назад)

    GLFWcursor* cursor_arrow_ = nullptr;  // курсор-стрелка для сброса при смене сцены
    std::string config_dir_;     // папка конфиг-файла (для default_model)
    std::string base_title_;     // базовая часть заголовка (путь/описание модели)
    std::string last_full_title_;  // кэш: обновляем окно только при смене строки
    std::string pending_file_;   // отложенная загрузка из drop-колбэка
    double last_frame_time_ = 0.0;  // время прошлого кадра (dt для анимаций)
    int width_ = 1280, height_ = 720;  // размер фреймбуфера, px
};
