#pragma once

#include "ui_panel.hpp"

#include <atomic>
#include <string>
#include <thread>

struct GLFWwindow;
class AnimationPlayer;
class Model;

// ---------------------------------------------------------------------------
// ImGuiPanel — реализация UiPanel на библиотеке Dear ImGui.
//
// Состав контролов ТОЧНО повторяет старую панель (GlPanel):
//   верхняя полоса — ползунки FILL (заполняющий свет) и LENS (объектив, мм);
//   нижняя полоса (видна только при наличии клипов) — PLAY/PAUSE, PREV/NEXT,
//   таймлайн с перемоткой, время/длительность, имя текущего клипа.
// Значения читаются и пишутся напрямую в Settings и AnimationPlayer —
// тот же контракт, что у GlPanel (bind_animation).
//
// Как это работает внутри:
//   - ImGui — immediate-mode GUI: каждый кадр заново описываем виджеты
//     (Begin/SliderFloat/Button/End), библиотека сама рисует их и обрабатывает
//     ввод. Отрисовка — через официальный бэкенд imgui_impl_opengl3
//     (у него свой мини-загрузчик GL, не конфликтует с нашим glad).
//   - Ввод получает бэкенд imgui_impl_glfw: он ставит СВОИ колбэки GLFW
//     поверх колбэков Application (цепочкой — старые не теряются).
//     Поэтому методы on_cursor/on_mouse_button/on_scroll здесь НЕ обрабатывают
//     события, а лишь сообщают, «захватил» ли ImGui ввод (WantCaptureMouse):
//     true = приложение не передаёт событие сцене (вращению/панораме/зуму).
//   - Курсором (стрелка/рука) управляет Application, как и раньше: бэкенду
//     запрещено менять курсор (ImGuiConfigFlags_NoMouseCursorChange).
//   - Шрифт с кириллицей грузится один раз при первой отрисовке
//     (путь и размер — из Settings, секция [imgui] конфига).
//
// Выбор реализации — ключом panel.backend в config/viewer.ini
// (единственное место выбора: Application::init_modules).
// ---------------------------------------------------------------------------
class ImGuiPanel : public UiPanel {
public:
    // window — окно GLFW приложения: на него бэкенд ImGui ставит свои
    // колбэки ввода (цепочкой к уже установленным колбэкам Application).
    explicit ImGuiPanel(GLFWwindow* window);

    void init() override;
    void destroy() override;
    void draw(int fb_w, int fb_h, Settings& s) override;

    // Захват ввода: true = событие осталось за ImGui, сцене не передаётся.
    bool on_cursor(double x, double y, int fb_w, int fb_h, Settings& s) override;
    bool on_mouse_button(int button, int action, double x, double y,
                         int fb_w, int fb_h, Settings& s) override;
    bool on_scroll(double yoff) override;
    bool wants_keyboard() const override;

    // update_hover: true = курсор вошёл/вышел из окна ImGui (сменился захват) —
    // Application по этому сигналу обновляет форму курсора.
    bool update_hover(double x, double y, int fb_w, int fb_h) override;
    bool hover() const override;

    // Привязать плеер анимаций модели (nullptr = нижняя полоса скрыта).
    void bind_animation(AnimationPlayer* player) override { player_ = player; }

    // Привязать модель для оверлея статистики (nullptr = оверлея нет).
    void bind_model(const Model* model) override { model_ = model; }

    // Привязать регистрацию ассоциаций файлов (nullptr = кнопки нет).
    void bind_desktop_integration(IDesktopIntegration* di) override { desktop_ = di; }

private:
    // Загрузить TTF-шрифт с кириллицей (один раз, при первой отрисовке).
    // Нет файла — встроенный шрифт ImGui (латиница) + предупреждение в консоль.
    void setup_font(const Settings& s);

    // Верхняя полоса: ползунки FILL и LENS (диапазоны — из Settings).
    void draw_top_bar(int fb_w, Settings& s);

    // Нижняя полоса анимаций: контролы плеера (вызывается при наличии клипов).
    void draw_anim_bar(int fb_w, int fb_h);

    // Оверлей статистики модели (треугольники/объекты/текстуры) в левом
    // верхнем углу под полосой; виден при show_stats и привязанной модели.
    void draw_stats_overlay();

    // Модальный диалог ассоциаций файлов (вопрос / зарегистрировано /
    // путь устарел + итог действия). Вызывается внутри окна верхней полосы.
    void draw_assoc_modal();

    // Запустить регистрацию (removed=false) или отмену (true) в фоновой нити:
    // утилиты могут работать секунды — UI не блокируем, показываем «идёт…».
    void start_assoc_action(bool removed);

    GLFWwindow* window_ = nullptr;       // окно приложения (не владеет)
    AnimationPlayer* player_ = nullptr;  // плеер модели (не владеет)
    const Model* model_ = nullptr;       // модель для статистики (не владеет)
    float top_bar_h_ = 0.0f;             // высота верхней полосы (якорь оверлея)
    IDesktopIntegration* desktop_ = nullptr;  // регистрация ассоциаций (не владеет)
    // Действие в диалоге ассоциаций: фоновая нить + итог register/unregister.
    // Результат (ok/error/removed) читается UI только после join нити.
    std::thread assoc_worker_;
    std::atomic<bool> assoc_finished_{false};
    bool assoc_busy_ = false;            // нить работает: экран «идёт…»
    bool assoc_done_ = false;            // показать итог действия
    bool assoc_ok_ = false;
    bool assoc_removed_ = false;         // итог — удаление (иначе регистрация)
    std::string assoc_error_;
    bool initialized_ = false;           // init() выполнен (защита destroy)
    bool font_ready_ = false;            // шрифт уже загружен
    bool last_capture_ = false;          // прошлый захват мыши (для update_hover)
};
