#pragma once

#include "file_list_ui.hpp"

// ---------------------------------------------------------------------------
// ImGuiFileListUi — список файлов на Dear ImGui (backend = "imgui", дефолт).
// Стандартные виджеты (Selectable), родная прокрутка колеса, КИРИЛЛИЦА в
// именах файлов и папок (шрифт DejaVu с диапазоном Cyrillic грузит ImGuiPanel).
// Цвета — из секции [filemanager] конфига (те же ключи, что у GL-списка).
//
// Контекст ImGui и бэкенды создаёт ImGuiPanel (панель 3D-сцены): при
// backend = imgui она регистрируется и инициализируется ПЕРВОЙ, поэтому к
// моменту init списка контекст уже существует. Список лишь использует его
// и делает свой цикл кадра (NewFrame/Render) — панель в этой сцене не рисуется.
// Ввод ImGui получает через колбэки GLFW бэкенда (цепочка к Application);
// клики обрабатываются внутри draw, поэтому методы мыши — no-op.
// ---------------------------------------------------------------------------
class ImGuiFileListUi : public IFileListUi {
public:
    void init() override;
    void destroy() override;
    void draw(FileBrowser& b, const Settings& s, int fb_w, int fb_h) override;

private:
    int last_selected_ = -1;   // для авто-подкрутки к выделению при смене клавишами
};