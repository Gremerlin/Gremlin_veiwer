#pragma once

struct Settings;
class AnimationPlayer;

// ---------------------------------------------------------------------------
// UiPanel — ИНТЕРФЕЙС панели управления (абстрактный класс).
//
// Зачем: приложение общается с панелью только через эти методы и не знает,
// КАК она нарисована. Сегодня реализация — самописный OpenGL (GlPanel),
// завтра можно подключить GUI-библиотеку (например, Dear ImGui): достаточно
// написать новый класс-наследник UiPanel, и сцена/рендер не изменятся.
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

    // Привязать состояние проигрывания анимаций (nullptr = анимаций нет).
    // Панель с контролами анимаций (play/pause, таймлайн, клипы) читает и
    // меняет его напрямую — по аналогии с Settings для ползунков.
    // Реализации без контролов анимаций могут игнорировать (дефолт — no-op).
    virtual void bind_animation(AnimationPlayer* player) { (void)player; }
};