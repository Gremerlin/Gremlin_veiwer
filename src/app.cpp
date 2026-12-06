#include "app.hpp"
#include "config.hpp"
#include "gl_panel.hpp"
#include "goblin.hpp"
#include "imgui_panel.hpp"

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

    // Конфиг читаем ДО создания модулей: ключ panel.backend выбирает
    // реализацию панели (GlPanel или ImGuiPanel) в init_modules.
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

    init_modules();
    init_scene(argc, argv);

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

void Application::init_modules() {
    renderer_.init();
    gizmo_.init();
    // Панель создаётся через интерфейс UiPanel: здесь единственное место,
    // где выбирается реализация — ключом panel.backend из конфига.
    // "gl" — старая самописная панель; "imgui" (дефолт) — Dear ImGui.
    if (settings_.panel_backend == "gl") {
        panel_ = std::make_unique<GlPanel>();
    } else {
        if (settings_.panel_backend != "imgui") {
            std::cerr << "Неизвестный panel.backend = '" << settings_.panel_backend
                      << "', использую imgui.\n";
        }
        panel_ = std::make_unique<ImGuiPanel>(window_);
    }
    panel_->init();
    // Панель управляет проигрыванием анимаций модели (нижняя полоса).
    panel_->bind_animation(&model_.player);
    cursor_arrow_ = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    cursor_hand_ = glfwCreateStandardCursor(GLFW_HAND_CURSOR);
}

void Application::init_scene(int argc, char** argv) {
    // Конфиг уже прочитан в run() до создания модулей (settings_ заполнены).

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

    // Стартовая камера: вписать модель или взять числа из конфига.
    // На последующие загрузки модели это не влияет — камера не трогается.
    if (settings_.fit_on_start) {
        // Стартовое вписывание: дефолтный вид + точная посадка по проценту
        // заполнения из конфига (углы при старте и так дефолтные).
        const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
        camera_.fit(model_.aabb_min, model_.aabb_max, aspect,
                    settings_.focal_mm, settings_.fit_percent);
    } else {
        camera_.target = settings_.cam_target;
        camera_.distance = settings_.cam_distance;
        camera_.yaw = settings_.cam_yaw;
        camera_.pitch = settings_.cam_pitch;
    }

    // Сетка фиксированного размера: загрузка модели не меняет масштаб сцены.
    grid_.build(settings_.grid_size, settings_.grid_divisions);
    gizmo_.configure(settings_.gizmo_size, settings_.gizmo_margin, settings_.gizmo_top_margin);
}

void Application::frame() {
    // Отложенная загрузка из drag-and-drop (колбэк только запоминает путь).
    if (!pending_file_.empty()) {
        load_model(pending_file_);
        pending_file_.clear();
    }

    // Шаг анимаций модели: dt от прошлого кадра (clamp — защита от скачка
    // после сворачивания окна/паузы). Затем пересчёт позы (ноды + кости).
    const double now = glfwGetTime();
    const double dt = std::min(now - last_frame_time_, 0.1);
    last_frame_time_ = now;
    if (model_.player.playing) {
        model_.player.update(dt);
    }
    model_.update_pose();

    update_view_anim();

    renderer_.draw_scene(camera_, model_, grid_, settings_, width_, height_);
    gizmo_.draw(camera_, width_, height_, settings_.focal_mm);
    panel_->draw(width_, height_, settings_);

    glfwSwapBuffers(window_);
    glfwPollEvents();
}

void Application::shutdown() {
    model_.clear();
    grid_.destroy();
    gizmo_.destroy();
    panel_->destroy();
    glfwDestroyCursor(cursor_arrow_);
    glfwDestroyCursor(cursor_hand_);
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
    // Параметры проигрывания — из конфига; камера и сетка не трогаются.
    model_.player.speed = settings_.anim_speed;
    model_.player.loop = settings_.anim_loop;
    model_.player.playing = settings_.anim_autoplay && model_.player.has_clips();
    set_title(file);
    std::cout << "Загружено: " << file << std::endl;
    if (model_.player.has_clips()) {
        std::cout << "Анимаций: " << model_.clips.size()
                  << " (пробел — play/pause, панель внизу окна)" << std::endl;
    }
    return true;
}

void Application::set_title(const std::string& path) {
    glfwSetWindowTitle(window_, ("model-viewer — " + path).c_str());
}

void Application::start_view_anim(int face) {
    float yaw = 0.0f, pitch = 0.0f;
    ViewGizmo::view_angles(face, yaw, pitch);
    // Кратчайший путь по yaw: разница углов, приведённая к диапазону (−180, 180].
    const float dyaw = std::fmod(yaw - camera_.yaw + 540.0f, 360.0f) - 180.0f;
    anim_.active = true;
    anim_.t0 = glfwGetTime();
    anim_.from_yaw = camera_.yaw;
    anim_.from_pitch = camera_.pitch;
    anim_.to_yaw = camera_.yaw + dyaw;
    anim_.to_pitch = pitch;
}

void Application::update_view_anim() {
    if (!anim_.active) return;
    double k = (glfwGetTime() - anim_.t0) / 0.3;  // длительность ~0.3 с
    if (k >= 1.0) {
        k = 1.0;
        anim_.active = false;
    }
    // smoothstep: плавный разгон и торможение вместо линейного движения.
    const float e = static_cast<float>(k * k * (3.0 - 2.0 * k));
    camera_.yaw = anim_.from_yaw + (anim_.to_yaw - anim_.from_yaw) * e;
    camera_.pitch = anim_.from_pitch + (anim_.to_pitch - anim_.from_pitch) * e;
}

void Application::frame_model() {
    // F: вписать модель в текущий вид — поворот камеры СОХРАНЯЕТСЯ,
    // меняются только target (центр модели) и distance (точное вписывание
    // в пропорции окна с учётом объектива и процента заполнения из конфига).
    anim_.active = false;
    const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
    camera_.frame(model_.aabb_min, model_.aabb_max, aspect,
                  settings_.focal_mm, settings_.fit_percent);
}

void Application::reset_camera() {
    // R: полный сброс — дефолтные углы (yaw 45°, pitch 20°) + вписывание.
    anim_.active = false;
    const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
    camera_.fit(model_.aabb_min, model_.aabb_max, aspect,
                settings_.focal_mm, settings_.fit_percent);
}

// ---------------------------------------------------------------------------
// Обработчики ввода
// ---------------------------------------------------------------------------

void Application::on_framebuffer_size(int w, int h) {
    width_ = std::max(w, 1);
    height_ = std::max(h, 1);
    glViewport(0, 0, width_, height_);
}

void Application::on_cursor(double x, double y) {
    const float dx = static_cast<float>(x - last_x_);
    const float dy = static_cast<float>(y - last_y_);
    last_x_ = x;
    last_y_ = y;

    // Приоритет: панель (тащит ползунок?) → панорама → вращение → гизмо → hover.
    if (panel_->on_cursor(x, y, width_, height_, settings_)) {
        return;
    }
    if (panning_) {
        camera_.pan(dx, dy, static_cast<float>(height_));
    } else if (rotating_) {
        camera_.orbit(dx, dy);
    } else if (gizmo_drag_) {
        camera_.orbit(dx, dy);
        const double mdx = x - gizmo_press_x_;
        const double mdy = y - gizmo_press_y_;
        if (mdx * mdx + mdy * mdy > 16.0) gizmo_moved_ = true;  // порог клика 4 px
    } else {
        // Свободное движение: подсветка ползунка/грани и форма курсора.
        const bool panel_changed = panel_->update_hover(x, y, width_, height_);
        const int face = panel_->hover() ? -1
            : gizmo_.pick(x, y, camera_, width_, height_, settings_.focal_mm);
        if (panel_changed || face != gizmo_.hover()) {
            gizmo_.set_hover(face);
            glfwSetCursor(window_, (panel_->hover() || face >= 0) ? cursor_hand_ : cursor_arrow_);
        }
    }
}

void Application::on_mouse_button(int button, int action, int mods) {
    double x = 0.0, y = 0.0;
    glfwGetCursorPos(window_, &x, &y);

    if (action == GLFW_PRESS) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            if (panel_->on_mouse_button(button, action, x, y, width_, height_, settings_)) {
                // Панель забрала нажатие (клик по ползунку).
            } else if (mods & GLFW_MOD_SHIFT) {
                panning_ = true;  // Shift+ЛКМ — панорама
            } else {
                const int face = gizmo_.pick(x, y, camera_, width_, height_, settings_.focal_mm);
                if (face >= 0) {
                    // Нажатие на гизмо: возможно вращение за кубик или клик-снап.
                    anim_.active = false;
                    gizmo_drag_ = true;
                    gizmo_moved_ = false;
                    gizmo_face_ = face;
                    gizmo_press_x_ = x;
                    gizmo_press_y_ = y;
                } else {
                    anim_.active = false;
                    rotating_ = true;
                    gizmo_.set_hover(-1);
                    glfwSetCursor(window_, cursor_arrow_);
                }
            }
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            panning_ = true;
        }
        glfwGetCursorPos(window_, &last_x_, &last_y_);
    } else if (action == GLFW_RELEASE) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            panel_->on_mouse_button(button, action, x, y, width_, height_, settings_);
            // Клик без движения — снап к виду грани; drag — свободное вращение.
            if (gizmo_drag_ && !gizmo_moved_) {
                start_view_anim(gizmo_face_);
            }
            rotating_ = false;
            panning_ = false;
            gizmo_drag_ = false;
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            panning_ = false;
        }
    }
}

void Application::on_scroll(double yoff) {
    // Панель может забрать колесо себе (например, прокрутка окна ImGui) —
    // тогда зум камеры не делаем. GlPanel колесо не использует (дефолт false).
    if (panel_->on_scroll(yoff)) return;
    camera_.zoom(static_cast<float>(yoff));
}

void Application::on_key(int key, int action) {
    if (action != GLFW_PRESS) return;
    // Панель удерживает клавиатуру (ввод текста в поле GUI) — горячие клавиши
    // не срабатывают, чтобы не мешать печати. У GlPanel всегда false.
    if (panel_->wants_keyboard()) return;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window_, GLFW_TRUE);
    if (key == GLFW_KEY_W) settings_.wireframe = !settings_.wireframe;
    if (key == GLFW_KEY_G) settings_.show_grid = !settings_.show_grid;
    if (key == GLFW_KEY_F) frame_model();   // вписать, сохранив поворот
    if (key == GLFW_KEY_R) reset_camera();  // полный сброс вида
    if (key == GLFW_KEY_SPACE) model_.player.toggle_play();  // анимации: play/pause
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

void Application::key_cb(GLFWwindow* w, int key, int, int action, int) {
    static_cast<Application*>(glfwGetWindowUserPointer(w))->on_key(key, action);
}

void Application::drop_cb(GLFWwindow* w, int count, const char** paths) {
    if (count > 0 && paths[0]) {
        static_cast<Application*>(glfwGetWindowUserPointer(w))->on_drop(paths[0]);
    }
}