#include "imgui_file_list.hpp"
#include "gl_file_list.hpp"
#include "settings.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <iostream>

namespace {

// Имя окна списка. Префикс "##" скрывает имя из заголовка, но позволяет
// находить окно по имени (ImGui::FindWindowByName) — как у полос панели.
constexpr const char* kWindowName = "##viewer_file_manager";

// Окно на всё приложение: без заголовка/перемещения/resize/сворачивания;
// прокрутка разрешена (список может быть длиннее окна).
constexpr ImGuiWindowFlags kWindowFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoSavedSettings;

constexpr float kFooterH = 28.0f;   // полоса подсказки/статуса снизу

}  // namespace

// ---------------------------------------------------------------------------
// Жизненный цикл: контекст/бэкенды принадлежат ImGuiPanel (см. заголовок) —
// здесь только сброс состояния.
// ---------------------------------------------------------------------------

void ImGuiFileListUi::init() {
    last_selected_ = -1;
}

void ImGuiFileListUi::destroy() {
    last_selected_ = -1;
}

// ---------------------------------------------------------------------------
// Отрисовка: свой цикл кадра ImGui (панель в этой сцене не рисуется).
// ---------------------------------------------------------------------------

void ImGuiFileListUi::draw(FileBrowser& b, const Settings& s, int fb_w, int fb_h) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(fb_w), static_cast<float>(fb_h)));

    // Цвета из [filemanager] — те же ключи, что у GL-списка.
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(s.fm_background.r, s.fm_background.g,
                                                    s.fm_background.b, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(s.fm_select_color.r, s.fm_select_color.g,
                                                  s.fm_select_color.b, 0.45f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.06f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(s.fm_select_color.r, s.fm_select_color.g,
                                                        s.fm_select_color.b, 0.65f));
    ImGui::Begin(kWindowName, nullptr, kWindowFlags);

    // Заголовок: текущий путь (кириллица отображается — шрифт DejaVu).
    ImGui::TextUnformatted(b.dir.string().c_str());
    ImGui::Separator();

    // Список строк с родной прокруткой ImGui (колесо работает само).
    ImGui::BeginChild("##fm_list", ImVec2(0.0f, -kFooterH), false);
    for (int i = 0; i < static_cast<int>(b.entries.size()); ++i) {
        const FileEntry& e = b.entries[static_cast<size_t>(i)];
        const ImVec4 color = e.is_dir
            ? ImVec4(s.fm_dir_color.r, s.fm_dir_color.g, s.fm_dir_color.b, 1.0f)
            : ImVec4(s.fm_text_color.r, s.fm_text_color.g, s.fm_text_color.b, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        // Папки помечаем хвостовым «/» — как в GL-списке.
        const std::string label = e.name + (e.is_dir && e.name != ".." ? "/" : "");
        if (ImGui::Selectable(label.c_str(), i == b.selected)) {
            b.selected = i;   // клик — выбор (пишем в состояние напрямую)
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
            b.activate_request = i;   // двойной клик — запрос «открыть» к сцене
        }
        // Выделение сменилось клавишами — подкрутить список к нему.
        if (i == b.selected && b.selected != last_selected_) {
            ImGui::SetScrollHereY(0.5f);
        }
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    last_selected_ = b.selected;

    // Подсказка снизу (кириллица доступна) и статус ошибки красным.
    if (!b.status.empty()) {
        ImGui::TextColored(ImVec4(0.91f, 0.26f, 0.35f, 1.0f), "%s", b.status.c_str());
        ImGui::SameLine();
    }
    ImGui::TextDisabled("Enter — открыть / Backspace — вверх / O — назад");

    ImGui::End();
    ImGui::PopStyleColor(4);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// ---------------------------------------------------------------------------
// Фабрика списка файлов: единственное место выбора backend. Ключ ТОТ ЖЕ,
// что у панели (panel.backend) — весь интерфейс следует одной установке.
// Объявлена в file_list_ui.hpp; определена здесь — в реализации по умолчанию,
// образец create_panel() в imgui_panel.cpp.
// ---------------------------------------------------------------------------
std::unique_ptr<IFileListUi> create_file_list_ui(const Settings& s) {
    if (s.panel_backend == "gl") {
        return std::make_unique<GlFileListUi>();
    }
    if (s.panel_backend != "imgui") {
        std::cerr << "Неизвестный panel.backend = '" << s.panel_backend
                  << "', использую imgui.\n";
    }
    return std::make_unique<ImGuiFileListUi>();
}