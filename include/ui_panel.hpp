#pragma once

#include <memory>

struct Settings;
class AnimationPlayer;
class IDesktopIntegration;
class Model;
struct GLFWwindow;

// ---------------------------------------------------------------------------
// UiPanel — ИНТЕРФЕЙС панели управления (абстрактный класс).
//
// Зачем: приложение общается с панелью только через эти методы и не знает,
// КАК она нарисована. Реализаций две, выбор — ключом panel.backend в конфиге:
//   GlPanel    — самописная панель на OpenGL (шрифт 5x7, латиница);
//   ImGuiPanel — панель на библиотеке Dear ImGui (кириллица, виджеты).
// Новую реализацию достаточно унаследовать от UiPanel — сцена/рендер
// не изменятся.
//
// Контракт событий мыши (координаты GLFW, y вниз):
//   on_cursor / on_mouse_button возвращают true, если панель ПОГЛОТИЛА
//   событие — тогда приложение не передаёт его сцене (вращению/панораме).
//   Это тот же паттерн, что «ImGui wants capture mouse» у GUI-библиотек.
//
// Значения ползунков панель читает и пишет прямо в Settings (единый
// источник правды): fill_intensity и focal_mm.
// ---------------------------------------------------------------------------
class UiPanel {
public:
    virtual ~UiPanel() = default;

    // Создать/освободить ресурсы (вызывать после создания GL-контекста).
    virtual void init() = 0;
    virtual void destroy() = 0;

    // Отрисовка панели поверх сцены.
    virtual void draw(int fb_w, int fb_h, Settings& s) = 0;

    // Движение курсора: true = панель тащит ползунок и забирает событие.
    virtual bool on_cursor(double x, double y, int fb_w, int fb_h, Settings& s) = 0;

    // Нажатие/отпускание кнопки (button/action — значения GLFW).
    // true = событие поглощено панелью.
    virtual bool on_mouse_button(int button, int action, double x, double y,
                                 int fb_w, int fb_h, Settings& s) = 0;

    // Обновить подсветку ползунка под курсором (вызывается в «свободном»
    // режиме, когда не идёт вращение/панорама). true = состояние изменилось.
    virtual bool update_hover(double x, double y, int fb_w, int fb_h) = 0;

    // Курсор над панелью (для формы курсора «рука»).
    virtual bool hover() const = 0;

    // Колесо мыши: true = панель забрала прокрутку (например, ImGui
    // прокручивает список под курсором), сцене зум не передаётся.
    // Дефолт — не забирает: старая панель (GlPanel) колесо не использует.
    virtual bool on_scroll(double yoff) { (void)yoff; return false; }

    // true = панель удерживает клавиатуру (идёт ввод текста в поле GUI).
    // Приложение в этом случае НЕ обрабатывает горячие клавиши (G/W/F/пробел),
    // чтобы они не срабатывали во время печати. Дефолт — клавиатура свободна.
    virtual bool wants_keyboard() const { return false; }

    // Привязать состояние проигрывания анимаций (nullptr = анимаций нет).
    // Панель с контролами анимаций (play/pause, таймлайн, клипы) читает и
    // меняет его напрямую — по аналогии с Settings для ползунков.
    // Реализации без контролов анимаций могут игнорировать (дефолт — no-op).
    virtual void bind_animation(AnimationPlayer* player) { (void)player; }

    // Привязать модель для оверлея статистики (кнопка «Статистика» / клавиша I
    // переключает Settings::show_stats; панель читает Model::stats() сама).
    // nullptr = модели нет. Реализации без оверлея могут игнорировать.
    virtual void bind_model(const Model* model) { (void)model; }

    // Привязать регистрацию ассоциаций файлов (кнопка «Ассоциации…» и диалог).
    // Панель вызывает методы сама; nullptr = кнопки нет. Реализации без этой
    // кнопки могут игнорировать (дефолт — no-op, как у bind_animation).
    virtual void bind_desktop_integration(IDesktopIntegration* di) { (void)di; }
};

// ---------------------------------------------------------------------------
// Фабрика: единственное место, где выбирается конкретная реализация панели.
// Выбор определяется конфигом (Settings::panel_backend, читается ядром):
//   "gl"    — GlPanel (самописная панель на OpenGL);
//   "imgui" — ImGuiPanel (Dear ImGui, дефолт; неизвестное значение → imgui).
// Образец — create_model_loader() в model_loader.hpp: сцена вызывает фабрику
// и владеет готовой панелью, НЕ зная конкретного backend. Ядро панель не
// рисует и не хранит — UI принадлежит сцене. window нужен ImGuiPanel для
// бэкенда GLFW (GlPanel его игнорирует).
// ---------------------------------------------------------------------------
std::unique_ptr<UiPanel> create_panel(const Settings& s, GLFWwindow* window);