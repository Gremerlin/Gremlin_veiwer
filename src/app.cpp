#include "app.hpp"
#include "config.hpp"
#include "file_manager_view.hpp"
#include "goblin.hpp"
#include "model_view.hpp"
#include "uv_view.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

// ---------------------------------------------------------------------------
// Жизненный цикл
// ---------------------------------------------------------------------------

int Application::run(int argc, char** argv) {
    if (!glfwInit()) {
        std::cerr << "Не удалось инициализировать GLFW" << std::endl;
        return 1;
    }
    if (!init_window()) {
        glfwTerminate();
        return 1;
    }

    // Конфиг читаем ДО загрузки модели и создания сцен: settings_ задаёт
    // и стартовую модель, и вид сцен («как они должны выглядеть»).
    // Нет файла/ключа — работают дефолты Settings.
    Config cfg;
    cfg.load("config/viewer.ini");
    cfg.apply(settings_);
    config_dir_ = cfg.dir();

    // Колбэки GLFW — статические функции; экземпляр Application они получают
    // через user pointer окна. Так обходимся без глобальных переменных.
    glfwSetWindowUserPointer(window_, this);
    glfwGetFramebufferSize(window_, &width_, &height_);
    glViewport(0, 0, width_, height_);

    glfwSetFramebufferSizeCallback(window_, framebuffer_size_cb);
    glfwSetCursorPosCallback(window_, cursor_pos_cb);
    glfwSetMouseButtonCallback(window_, mouse_button_cb);
    glfwSetScrollCallback(window_, scroll_cb);
    glfwSetKeyCallback(window_, key_cb);
    glfwSetDropCallback(window_, drop_cb);

    glEnable(GL_DEPTH_TEST);   // буфер глубины: ближние поверхности закрывают дальние
    glEnable(GL_MULTISAMPLE);  // сглаживание краёв (MSAA x4)
    glEnable(GL_CULL_FACE);    // не рисуем задние стороны треугольников

    init_scene(argc, argv);    // стартовая модель (сцены ссылаются на неё)
    init_modules();            // регистрация сцен + их init/enter

    last_frame_time_ = glfwGetTime();
    while (!glfwWindowShouldClose(window_)) {
        frame();
    }
    shutdown();
    return 0;
}

bool Application::init_window() {
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    window_ = glfwCreateWindow(1280, 720, "model-viewer", nullptr, nullptr);
    if (!window_) {
        std::cerr << "Не удалось создать окно. Нужен OpenGL 3.3." << std::endl;
        return false;
    }
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);  // вертикальная синхронизация: без разрывов кадра

    // glad загружает адреса OpenGL-функций через GLFW.
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "Не удалось загрузить OpenGL" << std::endl;
        return false;
    }
    return true;
}

void Application::init_scene(int argc, char** argv) {
    // Приоритет стартовой модели: аргумент запуска > default_model > гоблин.
    std::string file;
    if (argc > 1) {
        file = argv[1];
    } else if (!settings_.default_model.empty()) {
        const std::string& p = settings_.default_model;
        // Относительный путь разрешаем от папки конфиг-файла.
        file = (p[0] == '/') ? p : config_dir_ + "/" + p;
    }
    const bool loaded = !file.empty() && load_model(file);
    if (!loaded) {
        build_goblin(model_);
        if (!file.empty()) {
            set_title("гоблин (не удалось открыть файл)");
        } else {
            set_title("гоблин — перетащите модель в окно");
            std::cout << "Перетащите OBJ/glTF/FBX в окно или укажите путь аргументом.\n";
        }
    }
    // Стартовую камеру/сетку/гизмо настраивает 3D-сцена (ModelView::init),
    // а не ядро: это её инструменты. Последующие загрузки вписывают модель как по F.
}

void Application::init_modules() {
    // Курсор-стрелка ядра: сбрасывается при переключении сцен (у каждой сцены
    // свои инструменты/hover, поэтому при входе начинаем с нейтральной стрелки).
    cursor_arrow_ = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);

    // Единственное место регистрации сцен. Ядро знает конкретные типы сцен
    // только здесь; дальше работает через интерфейс ISceneView.
    // Новая сцена добавляется одной строкой push_back — клавиша U сразу
    // начинает переключать и её.
    scenes_.push_back(std::make_unique<ModelView>(model_, settings_, window_));
    scenes_.push_back(std::make_unique<UvView>(model_, settings_));
    // Файл-менеджер (клавиша O): запрос загрузки идёт через единую точку
    // load_model; при успехе ядро возвращает в 3D-вид (модель уже вписана как по F).
    file_manager_index_ = scenes_.size();
    scenes_.push_back(std::make_unique<FileManagerView>(model_, settings_,
        [this](const std::string& path) {
            if (!load_model(path)) return false;
            set_active_scene(0);   // 3D-вид — первая зарегистрированная сцена
            return true;
        }));

    for (auto& scene : scenes_) {
        scene->init(width_, height_);
    }
    active_ = 0;
    scenes_[active_]->on_enter();
    update_title();
}

void Application::frame() {
    // Отложенная загрузка из drag-and-drop (колбэк только запоминает путь).
    if (!pending_file_.empty()) {
        load_model(pending_file_);
        pending_file_.clear();
    }

    // Шаг анимаций модели (общие данные ядра): dt от прошлого кадра (clamp —
    // защита от скачка после сворачивания окна/паузы). Затем пересчёт позы.
    const double now = glfwGetTime();
    const double dt = std::min(now - last_frame_time_, 0.1);
    last_frame_time_ = now;
    if (model_.player.playing) {
        model_.player.update(dt);
    }
    model_.update_pose();

    // Кадр активной сцены (сцена сама рисует содержимое и свой UI поверх).
    scenes_[active_]->draw(width_, height_);
    update_title();

    glfwSwapBuffers(window_);
    glfwPollEvents();
}

void Application::shutdown() {
    // Сцены освобождаем в порядке, обратном созданию.
    for (auto it = scenes_.rbegin(); it != scenes_.rend(); ++it) {
        (*it)->destroy();
    }
    scenes_.clear();
    model_.clear();
    if (cursor_arrow_) glfwDestroyCursor(cursor_arrow_);
    glfwDestroyWindow(window_);
    glfwTerminate();
}

// ---------------------------------------------------------------------------
// Логика
// ---------------------------------------------------------------------------

bool Application::load_model(const std::string& file) {
    if (!model_.load(file)) {
        return false;
    }
    // Параметры проигрывания — из конфига; вид обновляют сцены (3D — вписывание).
    model_.player.speed = settings_.anim_speed;
    model_.player.loop = settings_.anim_loop;
    model_.player.playing = settings_.anim_autoplay && model_.player.has_clips();
    // Сцены обновляют зависящее от модели (UV — буферы; 3D — вписывание как по F).
    for (auto& scene : scenes_) {
        scene->on_model_loaded();
    }
    set_title(file);
    std::cout << "Загружено: " << file << std::endl;
    if (model_.player.has_clips()) {
        std::cout << "Анимаций: " << model_.clips.size()
                  << " (пробел — play/pause, панель внизу окна)" << std::endl;
    }
    return true;
}

void Application::set_title(const std::string& base) {
    base_title_ = base;
    update_title();
}

void Application::update_title() {
    // Заголовок = база (путь/описание модели) + статус активной сцены.
    std::string full = "model-viewer — " + base_title_;
    if (!scenes_.empty()) {
        const std::string st = scenes_[active_]->title();
        if (!st.empty()) full += " — " + st;
    }
    if (full != last_full_title_) {
        glfwSetWindowTitle(window_, full.c_str());
        last_full_title_ = full;
    }
}

void Application::switch_scene() {
    if (scenes_.size() < 2) return;   // одна сцена — переключать нечего
    set_active_scene((active_ + 1) % scenes_.size());
}

void Application::set_active_scene(size_t i) {
    if (i == active_ || i >= scenes_.size()) return;
    scenes_[active_]->on_exit();
    prev_scene_ = active_;   // запоминаем, откуда пришли (O возвращает назад)
    active_ = i;
    scenes_[active_]->on_enter();
    // Курсор сбрасываем на стрелку: у новой сцены свои инструменты/hover.
    glfwSetCursor(window_, cursor_arrow_);
    update_title();
}

void Application::toggle_file_manager() {
    // O — прямой переход в файл-менеджер и обратно в предыдущую сцену
    // (в отличие от U, которая циклически обходит весь реестр).
    if (active_ == file_manager_index_) set_active_scene(prev_scene_);
    else set_active_scene(file_manager_index_);
}

// ---------------------------------------------------------------------------
// Обработчики ввода: глобальные клавиши ядра, остальное — активной сцене
// ---------------------------------------------------------------------------

void Application::on_framebuffer_size(int w, int h) {
    width_ = std::max(w, 1);
    height_ = std::max(h, 1);
    glViewport(0, 0, width_, height_);
}

void Application::on_cursor(double x, double y) {
    scenes_[active_]->on_cursor(x, y, width_, height_);
}

void Application::on_mouse_button(int button, int action, int mods) {
    double x = 0.0, y = 0.0;
    glfwGetCursorPos(window_, &x, &y);
    scenes_[active_]->on_mouse_button(button, action, mods, x, y, width_, height_);
}

void Application::on_scroll(double yoff) {
    double x = 0.0, y = 0.0;
    glfwGetCursorPos(window_, &x, &y);
    scenes_[active_]->on_scroll(yoff, x, y, width_, height_);
}

void Application::on_key(int key, int action, int mods) {
    if (action != GLFW_PRESS) return;
    // Глобальные клавиши ядра (перехватываются до передачи сцене).
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(window_, GLFW_TRUE);
        return;
    }
    if (key == GLFW_KEY_U) {
        switch_scene();
        return;
    }
    if (key == GLFW_KEY_O) {
        toggle_file_manager();
        return;
    }
    // Остальные клавиши — инструменты активной сцены.
    scenes_[active_]->on_key(key, action, mods);
}

void Application::on_drop(const char* path) {
    // Колбэк может прийти в любой момент; загрузку делаем в кадре (frame()).
    pending_file_ = path;
}

// ---------------------------------------------------------------------------
// Статические колбэки GLFW → методы экземпляра
// ---------------------------------------------------------------------------

void Application::framebuffer_size_cb(GLFWwindow* w, int width, int height) {
    static_cast<Application*>(glfwGetWindowUserPointer(w))->on_framebuffer_size(width, height);
}

void Application::cursor_pos_cb(GLFWwindow* w, double x, double y) {
    static_cast<Application*>(glfwGetWindowUserPointer(w))->on_cursor(x, y);
}

void Application::mouse_button_cb(GLFWwindow* w, int button, int action, int mods) {
    static_cast<Application*>(glfwGetWindowUserPointer(w))->on_mouse_button(button, action, mods);
}

void Application::scroll_cb(GLFWwindow* w, double, double yoff) {
    static_cast<Application*>(glfwGetWindowUserPointer(w))->on_scroll(yoff);
}

void Application::key_cb(GLFWwindow* w, int key, int, int action, int mods) {
    static_cast<Application*>(glfwGetWindowUserPointer(w))->on_key(key, action, mods);
}

void Application::drop_cb(GLFWwindow* w, int count, const char** paths) {
    if (count > 0 && paths[0]) {
        static_cast<Application*>(glfwGetWindowUserPointer(w))->on_drop(paths[0]);
    }
}
