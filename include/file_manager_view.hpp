#pragma once

#include "file_list_ui.hpp"
#include "scene_view.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

class Model;
struct Settings;

// ---------------------------------------------------------------------------
// FileManagerView — СЦЕНА-ФАЙЛ-МЕНЕДЖЕР (реализация ISceneView, клавиша O).
// Простой браузер каталогов: побродить по папкам и выбрать одну модель.
// Отдельная сцена (а не системный диалог), потому что позже здесь появятся
// специальные возможности по организации расположения моделей на диске.
//
// Разделение ответственности (образец — ModelView ↔ UiPanel):
//   сцена — логика браузера: каталоги, листинг (scan_model_dir), активация,
//           клавиши навигации (вверх/вниз/Enter/Backspace — одинаковы для
//           обоих backend), запрос загрузки к ядру;
//   IFileListUi — отрисовка списка и мышь; реализацию выбирает фабрика
//           create_file_list_ui по ТОМУ ЖЕ ключу panel.backend, что и панель
//           (imgui дефолт / gl). Правило: весь интерфейс следует конфигу.
//
// Свои инструменты навигации:
//   вверх/вниз      — выбор строки;
//   Enter / двойной клик — открыть папку или загрузить модель;
//   Backspace / строка ".." — вверх по каталогу;
//   колесо          — прокрутка списка;
//   клик            — выбрать строку.
// Панель UI и гизмо здесь не рисуются — это инструменты 3D-сцены.
//
// Загрузка модели: сцена НЕ грузит файл сама, а вызывает колбэк open_file
// (ядро привязывает его к Application::load_model — единой точке загрузки).
// Успех → ядро переключает на 3D-вид, модель вписывается как по F.
// Неудача → остаёмся в менеджере, внизу строка статуса OPEN FAILED.
//
// Ссылается на общие данные ядра ТОЛЬКО ДЛЯ ЧТЕНИЯ: const Model& (путь
// текущей модели — для стартового каталога) и const Settings& (цвета и
// start_dir из секции [filemanager], panel.backend для фабрики списка).
// Каталог/выбор сохраняются между переключениями сцен; при входе список
// перечитывается (файлы могли измениться).
//
// Кириллица: при backend = imgui имена файлов отображаются корректно
// (шрифт DejaVu); при gl — шрифт 5x7 знает только заглавную латиницу
// (ограничение старой графики, как у GlPanel). Полный путь всегда виден
// в заголовке окна (title(), UTF-8).
// ---------------------------------------------------------------------------
class FileManagerView : public ISceneView {
public:
    // open_file — запрос к ядру «загрузи модель по пути»; true = загружено.
    FileManagerView(const Model& model, const Settings& settings,
                    std::function<bool(const std::string&)> open_file);

    void init(int fb_w, int fb_h) override;
    void destroy() override;
    void on_enter() override;
    void on_exit() override;
    void on_model_loaded() override;   // no-op: менеджер не зависит от модели
    void draw(int fb_w, int fb_h) override;
    void on_key(int key, int action, int mods) override;
    void on_cursor(double x, double y, int fb_w, int fb_h) override;
    void on_mouse_button(int button, int action, int mods,
                         double x, double y, int fb_w, int fb_h) override;
    void on_scroll(double yoff, double x, double y, int fb_w, int fb_h) override;
    std::string title() const override;   // «файл-менеджер: <каталог>»

private:
    void enter_dir(const std::filesystem::path& dir);  // перейти в каталог + перестроить список
    void rebuild_entries();       // листинг: «..» + scan_model_dir
    void activate(int index);     // открыть папку / загрузить модель / «..» вверх
    void move_selection(int delta);          // выбор строки (прокрутку делает UI)
    void process_activate_request();         // запрос «открыть» от UI (двойной клик)
    void set_status(const std::string& text);

    // Общие данные ядра (ссылки только для чтения, не владеет).
    const Model& model_;
    const Settings& settings_;
    std::function<bool(const std::string&)> open_file_;  // запрос загрузки к ядру

    FileBrowser browser_;                  // состояние браузера (plain data)
    std::unique_ptr<IFileListUi> ui_;      // список: backend выбирает фабрика по конфигу
};