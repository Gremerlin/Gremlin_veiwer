// Панель ImGuiPanel (Dear ImGui): отрисовка в скрытое окно + FBO.
// Проверяем: верхняя полоса рисуется, шрифт знает кириллицу, захват ввода
// (WantCaptureMouse) отдаётся приложению, drag ползунка LENS меняет focal_mm,
// кнопка «Статистика» переключает оверлей (мышь он не забирает),
// нижняя полоса анимаций появляется при наличии клипов.
// Образец структуры — ui_test.cpp (тест старой панели GlPanel).
//
// Две особенности ImGui, учтённые в тесте:
//   1. Новое окно с авто-высотой ПЕРВЫЙ кадр скрыто (ImGui измеряет размер),
//      поэтому перед чтением пикселей рисуем два кадра.
//   2. После End() прямоугольник последнего виджета (LastItemData) недоступен,
//      поэтому позиция ползунка LENS вычисляется из прямоугольника окна и
//      метрик стиля/шрифта — layout полосы фиксирован (см. draw_top_bar).
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_internal.h"  // FindWindowByName (версия ImGui зафиксирована)

#include "animation.hpp"
#include "desktop_integration.hpp"
#include "imgui_panel.hpp"
#include "model.hpp"
#include "settings.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    // Размер окна = размер FBO: ImGui берёт DisplaySize из окна GLFW.
    const int W = 800, H = 200;
    GLFWwindow* window = glfwCreateWindow(W, H, "imgui-panel-test", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return 1;

    GLuint fbo = 0, color = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;

    glViewport(0, 0, W, H);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.11f, 0.12f, 0.14f, 1.0f);  // фон просмотрщика (28, 31, 36)
    glClear(GL_COLOR_BUFFER_BIT);

    ImGuiPanel panel(window);
    panel.init();
    // Привязка регистрации ассоциаций добавляет кнопку «Ассоциации…» в полосу.
    // Ничего не регистрирует: запись в систему только по «Да» в диалоге.
    auto di = create_desktop_integration();
    panel.bind_desktop_integration(di.get());
    Settings s;  // дефолты: fill=0.35, focal=50, шрифт DejaVu с кириллицей
    panel.draw(W, H, s);  // кадр 0: новое окно измеряет авто-высоту (скрыто)
    panel.draw(W, H, s);  // кадр 1: полоса видна

    std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());

    // Пиксели, отличающиеся от фона (полоса нарисована). GL: y=0 — низ экрана,
    // поэтому верхняя полоса — строки [H-40, H), нижняя — [0, 40).
    const auto count_non_bg = [&](int y0, int y1) {
        int n = 0;
        for (int y = y0; y < y1; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = (static_cast<size_t>(y) * W + x) * 4;
                const int r = px[i], g = px[i + 1], b = px[i + 2];
                if (std::abs(r - 28) > 6 || std::abs(g - 31) > 6 || std::abs(b - 36) > 6) ++n;
            }
        }
        return n;
    };
    const int top_bar = count_non_bg(H - 40, H);

    // Шрифт с кириллицей: дефолтный font_path — системный DejaVuSans.ttf.
    ImGuiIO& io = ImGui::GetIO();
    const bool cyrillic = !io.Fonts->Fonts.empty() &&
                          io.Fonts->Fonts[0]->FindGlyph(static_cast<ImWchar>(L'Ж')) != nullptr;

    // --- Захват ввода: курсор в середине экрана (мимо полос) — не захвачен ---
    io.AddMousePosEvent(400.0f, 100.0f);
    panel.draw(W, H, s);
    const bool free_cursor = !panel.on_cursor(400, 100, W, H, s);
    const bool free_scroll = !panel.on_scroll(1.0);
    const bool free_hover = !panel.hover();

    // --- Курсор над верхней полосой — ImGui забирает события ---
    io.AddMousePosEvent(100.0f, 10.0f);
    panel.draw(W, H, s);
    const bool capt_cursor = panel.on_cursor(100, 10, W, H, s);
    const bool capt_button = panel.on_mouse_button(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 100, 10, W, H, s);
    const bool capt_scroll = panel.on_scroll(1.0);
    // update_hover сообщает о СМЕНЕ захвата: первый вызов true, повторный false.
    const bool hover_changed = panel.update_hover(100, 10, W, H);
    const bool hover_stable = !panel.update_hover(100, 10, W, H);

    // --- Drag ползунка LENS до правого края: focal_mm → lens_max (200) ---
    // Прямоугольник ползунка вычисляем из окна и метрик стиля: layout полосы
    // фиксирован (draw_top_bar): «Режим»-текст, выпадашка 200, кнопка
    // «Ассоциации…», кнопка «Статистика», FILL-текст, ползунок 180,
    // LENS-текст, ползунок 180.
    ImGuiWindow* top = ImGui::FindWindowByName("##viewer_top_bar");
    const ImGuiStyle& st = ImGui::GetStyle();
    const float slider_w = 180.0f;  // SetNextItemWidth в draw_top_bar
    const float combo_w = 200.0f;   // ширина выпадашки «Режим»
    const float btn_w = ImGui::CalcTextSize("Ассоциации…").x + st.FramePadding.x * 2.0f;
    const float stats_btn_w = ImGui::CalcTextSize("Статистика").x + st.FramePadding.x * 2.0f;
    const float x0 = top->Pos.x + st.WindowPadding.x;
    const float y0 = top->Pos.y + st.WindowPadding.y;
    const float lens_x = x0 + ImGui::CalcTextSize("Режим").x + st.ItemSpacing.x
                       + combo_w + st.ItemSpacing.x
                       + btn_w + st.ItemSpacing.x
                       + stats_btn_w + st.ItemSpacing.x
                       + ImGui::CalcTextSize("FILL").x + st.ItemSpacing.x
                       + slider_w + st.ItemSpacing.x
                       + ImGui::CalcTextSize("LENS").x + st.ItemSpacing.x;
    const float slider_h = ImGui::GetFontSize() + st.FramePadding.y * 2.0f;
    const ImRect r(ImVec2(lens_x, y0), ImVec2(lens_x + slider_w, y0 + slider_h));
    const float cy = (r.Min.y + r.Max.y) * 0.5f;
    io.AddMousePosEvent((r.Min.x + r.Max.x) * 0.5f, cy);
    panel.draw(W, H, s);                       // hover
    io.AddMouseButtonEvent(0, true);
    panel.draw(W, H, s);                       // нажатие: значение прыгает к позиции
    io.AddMousePosEvent(r.Max.x - 1.0f, cy);
    panel.draw(W, H, s);                       // drag к правому краю шкалы
    io.AddMouseButtonEvent(0, false);
    panel.draw(W, H, s);                       // отпускание
    const bool lens_drag = r.Max.x > r.Min.x && std::fabs(s.focal_mm - s.lens_max) < 2.0f;

    // --- Кнопка «Ассоциации…»: клик открывает модалку, Esc закрывает её ---
    // («Да» не нажимаем: регистрация в системе в тесте не выполняется.)
    const float btn_x = x0 + ImGui::CalcTextSize("Режим").x + st.ItemSpacing.x
                      + combo_w + st.ItemSpacing.x;
    io.AddMousePosEvent(btn_x + btn_w * 0.5f, y0 + slider_h * 0.5f);
    panel.draw(W, H, s);                       // hover
    io.AddMouseButtonEvent(0, true);
    panel.draw(W, H, s);                       // нажатие
    io.AddMouseButtonEvent(0, false);
    panel.draw(W, H, s);                       // отпускание: Button → OpenPopup
    // Вне кадра IsPopupOpen по имени небезопасен (пустой ID-стек) — AnyPopup.
    const bool assoc_open = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    // Открытая модалка удерживает клавиатуру: Esc не должен закрыть приложение.
    const bool assoc_kbd = panel.wants_keyboard();
    io.AddKeyEvent(ImGuiKey_Escape, true);
    panel.draw(W, H, s);                       // ImGui сам закрывает попап по Esc
    io.AddKeyEvent(ImGuiKey_Escape, false);
    panel.draw(W, H, s);
    const bool assoc_closed = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);

    // --- Статистика: кнопка переключает оверлей, оверлей не забирает мышь ---
    // Модель: один квад (2 треугольника) + одна GL-текстура.
    Model model;
    std::vector<Vertex> verts(4);
    model.meshes.push_back(Model::upload(verts, {0, 1, 2, 0, 2, 3}, 0, glm::vec3(0.8f)));
    GLuint model_tex = 0;
    glGenTextures(1, &model_tex);
    model.textures_gl.push_back(model_tex);
    panel.bind_model(&model);
    const ModelStats ms = model.stats();
    const bool stats_counts = ms.triangles == 2 && ms.objects == 1 && ms.textures == 1;

    const float stats_btn_x = x0 + ImGui::CalcTextSize("Режим").x + st.ItemSpacing.x
                            + combo_w + st.ItemSpacing.x
                            + btn_w + st.ItemSpacing.x;
    io.AddMousePosEvent(stats_btn_x + stats_btn_w * 0.5f, y0 + slider_h * 0.5f);
    panel.draw(W, H, s);                       // hover
    io.AddMouseButtonEvent(0, true);
    panel.draw(W, H, s);                       // нажатие
    io.AddMouseButtonEvent(0, false);
    panel.draw(W, H, s);                       // отпускание: show_stats = true
    const bool stats_toggled = s.show_stats;
    panel.draw(W, H, s);                       // кадр 0 оверлея: измерение (скрыт)
    glClear(GL_COLOR_BUFFER_BIT);
    panel.draw(W, H, s);                       // кадр 1: оверлей виден
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    // Оверлей под верхней полосой слева: строки [H-115, H-40) — только он.
    const int stats_px = count_non_bg(H - 115, H - 40);
    const bool stats_window = ImGui::FindWindowByName("##viewer_stats") != nullptr;
    // NoInputs: курсор над оверлеем — событие уходит сцене (вращению).
    io.AddMousePosEvent(60.0f, 70.0f);
    panel.draw(W, H, s);
    const bool stats_no_capture = !panel.on_cursor(60, 70, W, H, s);
    // Повторный клик выключает оверлей.
    io.AddMousePosEvent(stats_btn_x + stats_btn_w * 0.5f, y0 + slider_h * 0.5f);
    panel.draw(W, H, s);
    io.AddMouseButtonEvent(0, true);
    panel.draw(W, H, s);
    io.AddMouseButtonEvent(0, false);
    panel.draw(W, H, s);
    panel.draw(W, H, s);
    const bool stats_off = !s.show_stats &&
                           ImGui::FindWindowByName("##viewer_stats") == nullptr;

    // --- Нижняя полоса анимаций: появляется только при наличии клипов ---
    std::vector<SceneAnimation> clips(1);
    clips[0].name = "Тест";  // кириллица в имени клипа — ImGui её умеет
    clips[0].duration = 2.0;
    AnimationPlayer player;
    player.set_clips(&clips);
    panel.bind_animation(&player);
    panel.draw(W, H, s);  // кадр 0 нижней полосы: измерение авто-высоты (скрыта)
    glClear(GL_COLOR_BUFFER_BIT);
    panel.draw(W, H, s);  // кадр 1: обе полосы видны
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    const int anim_bar = count_non_bg(0, 40);
    const bool anim_window = ImGui::FindWindowByName("##viewer_anim_bar") != nullptr;

    std::printf("top_bar=%d cyrillic=%d free=%d%d%d capt=%d%d%d hover=%d%d\n",
                top_bar, cyrillic, free_cursor, free_scroll, free_hover,
                capt_cursor, capt_button, capt_scroll, hover_changed, hover_stable);
    std::printf("lens_drag=%d focal=%.1f anim_bar=%d anim_window=%d\n",
                lens_drag, s.focal_mm, anim_bar, anim_window);
    std::printf("assoc_open=%d assoc_kbd=%d assoc_closed=%d\n",
                assoc_open, assoc_kbd, assoc_closed);
    std::printf("stats: counts=%d toggled=%d px=%d window=%d no_capture=%d off=%d\n",
                stats_counts, stats_toggled, stats_px, stats_window,
                stats_no_capture, stats_off);

    const bool ok = top_bar > 5000 && cyrillic &&
                    free_cursor && free_scroll && free_hover &&
                    capt_cursor && capt_button && capt_scroll &&
                    hover_changed && hover_stable &&
                    lens_drag && anim_bar > 3000 && anim_window &&
                    assoc_open && assoc_kbd && assoc_closed &&
                    stats_counts && stats_toggled && stats_px > 500 &&
                    stats_window && stats_no_capture && stats_off;
    std::printf(ok ? "PASS: ImGui-панель рисуется и отдаёт захват ввода\n"
                   : "FAIL: проблема с ImGui-панелью\n");

    panel.destroy();
    model.clear();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glfwDestroyWindow(window);
    glfwTerminate();
    return ok ? 0 : 1;
}
