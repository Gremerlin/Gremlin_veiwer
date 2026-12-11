#include "imgui_panel.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "animation.hpp"
#include "desktop_integration.hpp"
#include "gl_panel.hpp"
#include "model.hpp"
#include "render_mode.hpp"
#include "settings.hpp"

#include <iostream>
#include <vector>

namespace {

// Имена окон-полос. Префикс "##" скрывает имя из заголовка (заголовка и так
// нет), но позволяет находить окно по имени (ImGui::FindWindowByName) —
// этим пользуется offscreen-тест imgui_panel_test.
constexpr const char* kTopBarName  = "##viewer_top_bar";
constexpr const char* kAnimBarName = "##viewer_anim_bar";
constexpr const char* kStatsName   = "##viewer_stats";

// Флаги окна «полоса, приклеенная к краю окна приложения»: без заголовка,
// без перемещения/resize/сворачивания, без прокрутки, без сохранения позиции.
constexpr ImGuiWindowFlags kBarFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
    ImGuiWindowFlags_NoSavedSettings;

}  // namespace

// ---------------------------------------------------------------------------
// Жизненный цикл
// ---------------------------------------------------------------------------

ImGuiPanel::ImGuiPanel(GLFWwindow* window) : window_(window) {}

void ImGuiPanel::init() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // Не писать imgui.ini в рабочую папку: позиции полос заданы кодом жёстко.
    io.IniFilename = nullptr;
    // Курсором управляет Application (стрелка/рука через hover()) — запрещаем
    // бэкенду менять курсор, чтобы он не спорил с приложением.
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    // Тёмная тема, близкая к прежним полосам просмотрщика.
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;     // полосы прямоугольные, как у GlPanel
    style.WindowBorderSize = 0.0f;
    style.FrameRounding = 3.0f;      // лёгкое скругление ползунков/кнопок
    style.WindowPadding = ImVec2(8.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 4.0f);

    // Бэкенды: GLFW — ввод (install_callbacks = true: свои колбэки цепочкой
    // к колбэкам Application), OpenGL3 — отрисовка поверх сцены (GL 3.3 core).
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    initialized_ = true;
}

void ImGuiPanel::destroy() {
    // Фоновая нить ассоциаций должна завершиться до разрушения панели/ядра.
    if (assoc_worker_.joinable()) assoc_worker_.join();
    if (!initialized_) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();  // восстанавливает прежние колбэки GLFW (Application)
    ImGui::DestroyContext();
    initialized_ = false;
    font_ready_ = false;
}

// ---------------------------------------------------------------------------
// Отрисовка (вызывается каждый кадр поверх сцены и гизмо)
// ---------------------------------------------------------------------------

void ImGuiPanel::setup_font(const Settings& s) {
    ImGuiIO& io = ImGui::GetIO();
    // Диапазон глифов: базовая латиница + кириллица (русский алфавит).
    const ImWchar* ranges = io.Fonts->GetGlyphRangesCyrillic();
    ImFont* font = nullptr;
    if (!s.imgui_font_path.empty()) {
        font = io.Fonts->AddFontFromFileTTF(s.imgui_font_path.c_str(),
                                            s.imgui_font_size, nullptr, ranges);
        if (!font) {
            std::cerr << "ImGui: не удалось загрузить шрифт '" << s.imgui_font_path
                      << "', использую встроенный (только латиница).\n";
        }
    }
    // Путь пустой или файл не открылся — встроенный шрифт (латиница).
    if (!font) {
        io.Fonts->AddFontDefault();
    }
}

void ImGuiPanel::draw(int fb_w, int fb_h, Settings& s) {
    // Шрифт грузится один раз: атлас текстуры строится при первом NewFrame.
    if (!font_ready_) {
        setup_font(s);
        font_ready_ = true;
    }

    // Стандартный цикл кадра ImGui: бэкенды обновляют ввод/время →
    // описываем виджеты → Render собирает команды → бэкенд рисует их в GL.
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    draw_top_bar(fb_w, s);
    if (s.show_stats && model_) {
        draw_stats_overlay();
    }
    if (player_ && player_->has_clips()) {
        draw_anim_bar(fb_w, fb_h);
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiPanel::draw_top_bar(int fb_w, Settings& s) {
    // Полоса вдоль всего верхнего края; высота (0) — автоматически по содержимому.
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(fb_w), 0.0f));
    ImGui::Begin(kTopBarName, nullptr, kBarFlags);

    // Режим вида — выпадающий список из реестра режимов (порядок реестра
    // совпадает с ViewMode). Пишет выбор прямо в Settings, как остальные.
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Режим");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.0f);
    const auto& modes = render_mode_registry();
    std::vector<const char*> labels;
    labels.reserve(modes.size());
    for (const auto& m : modes) labels.push_back(m.label);
    int mode = static_cast<int>(s.view_mode);
    if (ImGui::Combo("##view_mode", &mode, labels.data(), static_cast<int>(labels.size())))
        s.view_mode = static_cast<ViewMode>(mode);
    ImGui::SameLine();

    // Ассоциации файлов: кнопка открывает модальный диалог регистрации
    // (только при привязанной интеграции — bind_desktop_integration).
    if (desktop_) {
        if (ImGui::Button("Ассоциации…")) {
            assoc_done_ = false;
            assoc_error_.clear();
            ImGui::OpenPopup("Ассоциации файлов###assoc_modal");
        }
        ImGui::SameLine();
    }

    // Статистика модели — кнопка-переключатель оверлея (то же, что клавиша I).
    // Включённое состояние подсвечено цветом активной кнопки.
    const bool stats_on = s.show_stats;  // клик меняет флаг — Pop по состоянию Push
    if (stats_on)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button("Статистика")) s.show_stats = !s.show_stats;
    if (stats_on) ImGui::PopStyleColor();
    ImGui::SameLine();

    // FILL — интенсивность заполняющего света. SliderFloat читает и пишет
    // значение прямо в Settings (единый источник правды, как у GlPanel).
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("FILL");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f);
    ImGui::SliderFloat("##fill", &s.fill_intensity, s.fill_min, s.fill_max, "%.2f");

    // LENS — фокусное расстояние объектива в мм (сенсор 36 мм, как в Blender).
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("LENS");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f);
    ImGui::SliderFloat("##lens", &s.focal_mm, s.lens_min, s.lens_max, "%.0f mm");

    // Диалог ассоциаций — на том же уровне popup-стека, где был OpenPopup.
    draw_assoc_modal();

    top_bar_h_ = ImGui::GetWindowHeight();  // якорь для оверлея статистики
    ImGui::End();
}

void ImGuiPanel::draw_stats_overlay() {
    // Левый верхний угол под верхней полосой (справа сверху — гизмо).
    // NoInputs: оверлей только показывает числа, мышь проходит к сцене.
    ImGui::SetNextWindowPos(ImVec2(8.0f, top_bar_h_ + 8.0f));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin(kStatsName, nullptr,
                 kBarFlags | ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing);
    const ModelStats st = model_->stats();
    ImGui::Text("Треугольники: %zu", st.triangles);
    ImGui::Text("Объекты: %zu", st.objects);
    ImGui::Text("Текстуры: %zu", st.textures);
    ImGui::End();
}

void ImGuiPanel::start_assoc_action(bool removed) {
    assoc_removed_ = removed;   // для экрана «идёт…» пишет UI-нить, не воркер
    assoc_error_.clear();
    assoc_done_ = false;
    assoc_busy_ = true;
    assoc_finished_.store(false, std::memory_order_relaxed);
    // Утилиты (xdg-mime и др.) могут работать секунды — только в фоновой нити,
    // иначе окно приложения «не отвечает» всё время регистрации.
    assoc_worker_ = std::thread([this, removed] {
        assoc_ok_ = removed ? desktop_->unregister_associations(assoc_error_)
                            : desktop_->register_associations(assoc_error_);
        assoc_finished_.store(true, std::memory_order_release);
    });
}

void ImGuiPanel::draw_assoc_modal() {
    if (!desktop_) return;
    if (!ImGui::BeginPopupModal("Ассоциации файлов###assoc_modal", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                ImGuiWindowFlags_NoSavedSettings))
        return;

    // Идёт фоновая регистрация/отмена: UI не блокируем, диалог не закрываем.
    if (assoc_busy_) {
        if (assoc_finished_.load(std::memory_order_acquire)) {
            assoc_worker_.join();   // результат (ok/error) читается только после join
            assoc_busy_ = false;
            assoc_done_ = true;
        } else {
            ImGui::TextUnformatted(assoc_removed_ ? "Удаление ассоциаций…"
                                                  : "Регистрация ассоциаций…");
            ImGui::EndPopup();
            return;
        }
    }

    // Esc закрывает диалог. ImGui без keyboard-навигации сам модалки по Esc
    // не закрывает, а ядро в это время Esc не обрабатывает (wants_keyboard).
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();

    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);

    // Итог действия (регистрация/удаление): успех или текст ошибки.
    if (assoc_done_) {
        if (assoc_ok_) {
            ImGui::TextUnformatted(assoc_removed_
                                       ? "Готово: ассоциации удалены."
                                       : "Готово: ассоциации зарегистрированы.");
            ImGui::PopTextWrapPos();
            // OK возвращает к актуальному состоянию диалога.
            if (ImGui::Button("OK", ImVec2(120.0f, 0.0f))) assoc_done_ = false;
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
            ImGui::TextWrapped("Не удалось: %s", assoc_error_.c_str());
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();
            if (ImGui::Button("Закрыть", ImVec2(120.0f, 0.0f))) {
                assoc_done_ = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
        return;
    }

    // Экран по состоянию регистрации: вопрос / зарегистрировано / путь устарел.
    const std::string exe = executable_path();
    const AssocState st = desktop_->state();
    if (st == AssocState::None) {
        ImGui::TextUnformatted("Хотите, чтобы файлы форматов моделей открывались в Gremlin Viewer?");
        ImGui::TextDisabled("Форматы: OBJ, glTF/GLB, FBX, STL, PLY, DAE");
        ImGui::TextDisabled("Программа: %s", exe.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Да", ImVec2(120.0f, 0.0f))) start_assoc_action(false);
        ImGui::SameLine();
        if (ImGui::Button("Нет", ImVec2(120.0f, 0.0f))) ImGui::CloseCurrentPopup();
    } else if (st == AssocState::Current) {
        ImGui::TextUnformatted("Ассоциации зарегистрированы для текущего пользователя.");
        ImGui::TextDisabled("Программа: %s", exe.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Отменить ассоциации")) start_assoc_action(true);
        ImGui::SameLine();
        if (ImGui::Button("Закрыть", ImVec2(120.0f, 0.0f))) ImGui::CloseCurrentPopup();
    } else {  // Stale: программу перенесли — запись указывает на старый путь
        ImGui::TextUnformatted("Ассоциации указывают на старое место программы.");
        ImGui::TextDisabled("Текущий путь: %s", exe.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Перерегистрировать")) start_assoc_action(false);
        ImGui::SameLine();
        if (ImGui::Button("Отменить ассоциации")) start_assoc_action(true);
        ImGui::SameLine();
        if (ImGui::Button("Закрыть", ImVec2(120.0f, 0.0f))) ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

void ImGuiPanel::draw_anim_bar(int fb_w, int fb_h) {
    // Полоса вдоль всего нижнего края: якорь — левый НИЖНИЙ угол окна
    // (pivot 0,1), высота автоматически по содержимому.
    ImGui::SetNextWindowPos(ImVec2(0.0f, static_cast<float>(fb_h)),
                            ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(fb_w), 0.0f));
    ImGui::Begin(kAnimBarName, nullptr, kBarFlags);

    // PLAY/PAUSE — переключение проигрывания (то же, что пробел).
    if (ImGui::Button(player_->playing ? "PAUSE" : "PLAY")) {
        player_->toggle_play();
    }
    ImGui::SameLine();
    // PREV/NEXT — переключение клипов по кругу (время сбрасывается в 0).
    if (ImGui::Button("PREV")) player_->prev_clip();
    ImGui::SameLine();
    if (ImGui::Button("NEXT")) player_->next_clip();

    // Таймлайн: перемотка перетаскиванием (seek сам ограничивает время).
    const SceneAnimation* clip = player_->clip();
    const float duration = clip ? static_cast<float>(clip->duration) : 0.0f;
    if (duration > 0.0f) {
        ImGui::SameLine();
        float t = static_cast<float>(player_->time);
        ImGui::SetNextItemWidth(240.0f);
        if (ImGui::SliderFloat("##timeline", &t, 0.0f, duration, "%.2f s")) {
            player_->seek(t);
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%.2f / %.2f s", player_->time, duration);
    }

    // Имя текущего клипа: в ImGui доступна кириллица (у GlPanel шрифт 5x7
    // знал только заглавную латиницу, имена обрезались до 18 символов).
    if (clip && !clip->name.empty()) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(clip->name.c_str());
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Захват ввода: события получает бэкенд ImGui через свои колбэки GLFW,
// эти методы лишь сообщают приложению, забрал ли ImGui событие себе.
// ---------------------------------------------------------------------------

bool ImGuiPanel::on_cursor(double, double, int, int, Settings&) {
    // Курсор над окном ImGui (или тащится его виджет) — сцена не вращается.
    return ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiPanel::on_mouse_button(int, int, double, double, int, int, Settings&) {
    return ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiPanel::on_scroll(double) {
    // Колесо над окном ImGui — прокрутка его содержимого, а не зум камеры.
    return ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiPanel::wants_keyboard() const {
    // Идёт ввод текста в поле ImGui ИЛИ открыт попап/модалка — горячие клавиши
    // приложения молчат: Esc закрывает диалог средствами ImGui, а не приложение.
    return ImGui::GetIO().WantCaptureKeyboard ||
           ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
}

bool ImGuiPanel::update_hover(double, double, int, int) {
    // Захват мыши пересчитывается каждый кадр (NewFrame). Сообщаем приложению
    // о СМЕНЕ состояния (курсор вошёл/вышел из полосы) — оно обновит форму
    // курсора. Постоянный опрос — через hover().
    const bool now = ImGui::GetIO().WantCaptureMouse;
    const bool changed = now != last_capture_;
    last_capture_ = now;
    return changed;
}

bool ImGuiPanel::hover() const {
    return ImGui::GetIO().WantCaptureMouse;
}

// ---------------------------------------------------------------------------
// Фабрика панели: единственное место выбора backend (по конфигу).
// Объявлена в ui_panel.hpp; определена здесь — в реализации по умолчанию
// (ImGuiPanel), по аналогии с create_model_loader() в assimp_loader.cpp.
// Сцена (ModelView) вызывает её и владеет готовой панелью через интерфейс
// UiPanel, не зная конкретного backend. Ядро панель не создаёт и не рисует.
// ---------------------------------------------------------------------------
std::unique_ptr<UiPanel> create_panel(const Settings& s, GLFWwindow* window) {
    if (s.panel_backend == "gl") {
        return std::make_unique<GlPanel>();
    }
    if (s.panel_backend != "imgui") {
        std::cerr << "Неизвестный panel.backend = '" << s.panel_backend
                  << "', использую imgui.\n";
    }
    return std::make_unique<ImGuiPanel>(window);
}
