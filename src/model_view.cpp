#include "model_view.hpp"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------
// ModelView — 3D-сцена. Логика навигации/гизмо/панели перенесена из Application
// дословно (прежняя 3D-сцена просмотрщика); Application стал менеджером сцен.
// ---------------------------------------------------------------------------

ModelView::ModelView(Model& model, Settings& settings, GLFWwindow* window)
    : model_(model), settings_(settings), window_(window) {}

void ModelView::init(int fb_w, int fb_h) {
    fb_w_ = fb_w;
    fb_h_ = fb_h;

    renderer_.init();
    gizmo_.init();
    // Панель создаётся фабрикой по конфигу (panel.backend); сцена владеет ею
    // и дальше работает только через интерфейс UiPanel, не зная backend.
    panel_ = create_panel(settings_, window_);
    panel_->init();
    // Панель управляет проигрыванием анимаций модели (нижняя полоса).
    panel_->bind_animation(&model_.player);
    // Оверлей статистики (кнопка «Статистика» / клавиша I): панель читает модель.
    panel_->bind_model(&model_);
    // Кнопка «Ассоциации…»: сцена владеет регистрацией, панель вызывает её сама.
    desktop_ = create_desktop_integration();
    panel_->bind_desktop_integration(desktop_.get());
    cursor_arrow_ = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    cursor_hand_ = glfwCreateStandardCursor(GLFW_HAND_CURSOR);

    // Стартовая камера: вписать модель или взять числа из конфига.
    // Последующие загрузки вписывают модель сами (on_model_loaded, как по F).
    if (settings_.fit_on_start) {
        const float aspect = static_cast<float>(fb_w) / static_cast<float>(fb_h);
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

void ModelView::destroy() {
    if (panel_) panel_->destroy();
    renderer_.destroy();
    gizmo_.destroy();
    grid_.destroy();
    if (cursor_arrow_) glfwDestroyCursor(cursor_arrow_);
    if (cursor_hand_) glfwDestroyCursor(cursor_hand_);
    cursor_arrow_ = cursor_hand_ = nullptr;
}

void ModelView::on_enter() {
    // Камера/вид сохраняются между переключениями; сбрасываем только ввод.
    reset_input();
}

void ModelView::on_exit() {
    reset_input();
}

void ModelView::on_model_loaded() {
    // Правило просмотрщика: модель сразу после загрузки вписывается в окно —
    // как по F (поворот камеры сохраняется, меняются только target/distance).
    frame_model();
    // Плеер анимаций перенастраивается ядром (Application::load_model); панель
    // привязана к тому же объекту плеера, поэтому перепривязка не нужна.
}

void ModelView::reset_input() {
    rotating_ = panning_ = gizmo_drag_ = gizmo_moved_ = false;
    gizmo_face_ = -1;
    anim_.active = false;
    gizmo_.set_hover(-1);
}

void ModelView::draw(int fb_w, int fb_h) {
    fb_w_ = fb_w;
    fb_h_ = fb_h;
    update_view_anim();
    renderer_.draw_scene(camera_, model_, grid_, settings_, fb_w, fb_h);
    gizmo_.draw(camera_, fb_w, fb_h, settings_.focal_mm);
    panel_->draw(fb_w, fb_h, settings_);
}

std::string ModelView::title() const {
    return "";   // 3D-вид: заголовок — просто путь к модели (как раньше)
}

bool ModelView::ui_wants_keyboard() const {
    return panel_ && panel_->wants_keyboard();
}

// ---------------------------------------------------------------------------
// Логика вида
// ---------------------------------------------------------------------------

void ModelView::start_view_anim(int face) {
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

void ModelView::update_view_anim() {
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

void ModelView::frame_model() {
    // F: вписать модель в текущий вид — поворот камеры СОХРАНЯЕТСЯ,
    // меняются только target (центр модели) и distance (точное вписывание).
    anim_.active = false;
    const float aspect = static_cast<float>(fb_w_) / static_cast<float>(fb_h_);
    camera_.frame(model_.aabb_min, model_.aabb_max, aspect,
                  settings_.focal_mm, settings_.fit_percent);
}

void ModelView::reset_camera() {
    // R: полный сброс — дефолтные углы (yaw −45°, pitch 20°, вид как в Blender)
    // + вписывание.
    anim_.active = false;
    const float aspect = static_cast<float>(fb_w_) / static_cast<float>(fb_h_);
    camera_.fit(model_.aabb_min, model_.aabb_max, aspect,
                settings_.focal_mm, settings_.fit_percent);
}

// ---------------------------------------------------------------------------
// Ввод (координаты GLFW, y вниз). Панель фильтруется первой — её захват
// означает, что событие не доходит до навигации/гизмо (контракт UiPanel).
// ---------------------------------------------------------------------------

void ModelView::on_key(int key, int action, int mods) {
    (void)mods;
    if (action != GLFW_PRESS) return;
    // Панель удерживает клавиатуру (ввод текста в GUI) — горячие клавиши молчат.
    if (panel_->wants_keyboard()) return;
    // W: Lit↔Wireframe; из Unlit/Unlit+AO — в каркас, обратно — в свет.
    if (key == GLFW_KEY_W) {
        settings_.view_mode = settings_.view_mode == ViewMode::Wireframe
                                  ? ViewMode::Lit
                                  : ViewMode::Wireframe;
    }
    if (key == GLFW_KEY_G) settings_.show_grid = !settings_.show_grid;
    if (key == GLFW_KEY_I) settings_.show_stats = !settings_.show_stats;  // статистика модели
    if (key == GLFW_KEY_F) frame_model();   // вписать, сохранив поворот
    if (key == GLFW_KEY_R) reset_camera();  // полный сброс вида
    if (key == GLFW_KEY_SPACE) model_.player.toggle_play();  // анимации: play/pause
}

void ModelView::on_cursor(double x, double y, int fb_w, int fb_h) {
    const float dx = static_cast<float>(x - last_x_);
    const float dy = static_cast<float>(y - last_y_);
    last_x_ = x;
    last_y_ = y;

    // Приоритет: панель (тащит ползунок?) → панорама → вращение → гизмо → hover.
    if (panel_->on_cursor(x, y, fb_w, fb_h, settings_)) {
        return;
    }
    if (panning_) {
        camera_.pan(dx, dy, static_cast<float>(fb_h));
    } else if (rotating_) {
        camera_.orbit(dx, dy);
    } else if (gizmo_drag_) {
        camera_.orbit(dx, dy);
        const double mdx = x - gizmo_press_x_;
        const double mdy = y - gizmo_press_y_;
        if (mdx * mdx + mdy * mdy > 16.0) gizmo_moved_ = true;  // порог клика 4 px
    } else {
        // Свободное движение: подсветка ползунка/грани и форма курсора.
        const bool panel_changed = panel_->update_hover(x, y, fb_w, fb_h);
        const int face = panel_->hover() ? -1
            : gizmo_.pick(x, y, camera_, fb_w, fb_h, settings_.focal_mm);
        if (panel_changed || face != gizmo_.hover()) {
            gizmo_.set_hover(face);
            glfwSetCursor(window_, (panel_->hover() || face >= 0) ? cursor_hand_ : cursor_arrow_);
        }
    }
}

void ModelView::on_mouse_button(int button, int action, int mods,
                                double x, double y, int fb_w, int fb_h) {
    if (action == GLFW_PRESS) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            if (panel_->on_mouse_button(button, action, x, y, fb_w, fb_h, settings_)) {
                // Панель забрала нажатие (клик по ползунку).
            } else if (mods & GLFW_MOD_SHIFT) {
                panning_ = true;  // Shift+ЛКМ — панорама
            } else {
                const int face = gizmo_.pick(x, y, camera_, fb_w, fb_h, settings_.focal_mm);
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
        last_x_ = x;
        last_y_ = y;
    } else if (action == GLFW_RELEASE) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            panel_->on_mouse_button(button, action, x, y, fb_w, fb_h, settings_);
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

void ModelView::on_scroll(double yoff, double x, double y, int fb_w, int fb_h) {
    (void)x; (void)y; (void)fb_w; (void)fb_h;
    // Панель может забрать колесо себе (прокрутка окна ImGui) — тогда зум не делаем.
    if (panel_->on_scroll(yoff)) return;
    camera_.zoom(static_cast<float>(yoff));
}
