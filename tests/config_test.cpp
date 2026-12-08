// Оффлайн-тест INI-парсера (без OpenGL): значения, дефолты, типы, комментарии.
#include "config.hpp"
#include "settings.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>

int main() {
    const char* path = "config_test_tmp.ini";
    {
        std::ofstream out(path);
        out << "# комментарий\n"
               "; тоже комментарий\n"
               "[camera]\n"
               "focal_mm = 35\n"
               "fit_on_start = false\n"
               "target = 1, 2, 3\n"
               "[scene]\n"
               "background = 0.5, 0.6, 0.7\n"
               "grid_size = 25\n"
               "[light]\n"
               "fill_intensity = 1.25\n"
               "[model]\n"
               "default_model = ../assets/head.glb\n"
               "[panel]\n"
               "lens_max = 300\n"
               "backend = gl\n"
               "[imgui]\n"
               "font_size = 20\n"
               "font_path = /tmp/some_font.ttf\n"
               "[uv]\n"
               "line_color = 0.1, 0.2, 0.3\n"
               "fill_percent = 75\n";
    }

    Config cfg;
    bool ok = cfg.load(path);
    Settings s;
    cfg.apply(s);

    const auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    ok = ok && near(s.focal_mm, 35.0f) && !s.fit_on_start;
    ok = ok && s.cam_target == glm::vec3(1, 2, 3);
    ok = ok && s.background == glm::vec3(0.5f, 0.6f, 0.7f);
    ok = ok && near(s.grid_size, 25.0f) && near(s.fill_intensity, 1.25f);
    ok = ok && s.default_model == "../assets/head.glb" && near(s.lens_max, 300.0f);
    // Выбор реализации панели и оформление ImGui.
    ok = ok && s.panel_backend == "gl";
    ok = ok && near(s.imgui_font_size, 20.0f) && s.imgui_font_path == "/tmp/some_font.ttf";
    // Сцена UV-развёртки: цвета и процент заполнения.
    ok = ok && s.uv_line_color == glm::vec3(0.1f, 0.2f, 0.3f) && near(s.uv_fill_percent, 75.0f);
    // Отсутствующие ключи сохраняют дефолты Settings.
    ok = ok && near(s.ambient, 0.18f) && s.grid_divisions == 20 && s.show_grid;
    // Относительный путь разрешается от папки конфига.
    ok = ok && cfg.dir() == ".";

    // Несуществующий файл: load = false, дефолты нетронуты.
    Config missing;
    ok = ok && !missing.load("no_such_file_12345.ini");
    Settings d;
    missing.apply(d);
    ok = ok && near(d.focal_mm, 50.0f) && d.fit_on_start;
    // Дефолты новых ключей: панель ImGui, шрифт 16 px.
    ok = ok && d.panel_backend == "imgui" && near(d.imgui_font_size, 16.0f);
    // Дефолты [uv]: заполнение 90%, тёмный фон.
    ok = ok && near(d.uv_fill_percent, 90.0f) && d.uv_background == glm::vec3(0.08f, 0.08f, 0.09f);

    // --- Режим вида (scene.view_mode) и SSAO ---
    // Записать произвольный INI и применить к свежим Settings.
    const auto apply_ini = [&](const char* text) {
        { std::ofstream out(path); out << text; }
        Config c;
        c.load(path);
        Settings st;
        c.apply(st);
        return st;
    };
    // Все четыре строки разбираются; регистр не важен.
    ok = ok && apply_ini("[scene]\nview_mode = lit\n").view_mode == ViewMode::Lit;
    ok = ok && apply_ini("[scene]\nview_mode = WIREFRAME\n").view_mode == ViewMode::Wireframe;
    ok = ok && apply_ini("[scene]\nview_mode = unlit\n").view_mode == ViewMode::Unlit;
    ok = ok && apply_ini("[scene]\nview_mode = unlit_ao\n").view_mode == ViewMode::UnlitAo;
    // Неизвестное значение и отсутствие ключа — дефолт Lit.
    ok = ok && apply_ini("[scene]\nview_mode = bogus\n").view_mode == ViewMode::Lit;
    ok = ok && apply_ini("[scene]\nshow_grid = true\n").view_mode == ViewMode::Lit;
    // Миграция: легаси wireframe = true без view_mode → каркас.
    ok = ok && apply_ini("[scene]\nwireframe = true\n").view_mode == ViewMode::Wireframe;
    // view_mode важнее легаси wireframe.
    ok = ok && apply_ini("[scene]\nwireframe = true\nview_mode = unlit\n").view_mode == ViewMode::Unlit;
    // Строковое имя режима — обратное разбору.
    ok = ok && std::string(view_mode_to_string(ViewMode::UnlitAo)) == "unlit_ao";
    // [ssao]: переопределение, clamp выборок, дефолты без секции.
    const Settings ssao = apply_ini("[ssao]\nradius = 1.5\nbias = 0.1\nintensity = 0.5\nsamples = 999\n");
    ok = ok && near(ssao.ssao_radius, 1.5f) && near(ssao.ssao_bias, 0.1f);
    ok = ok && near(ssao.ssao_intensity, 0.5f) && ssao.ssao_samples == 64;
    ok = ok && apply_ini("[ssao]\nsamples = 0\n").ssao_samples == 1;
    ok = ok && near(d.ssao_radius, 0.5f) && near(d.ssao_bias, 0.025f);
    ok = ok && near(d.ssao_intensity, 1.0f) && d.ssao_samples == 32;

    std::remove(path);
    std::printf(ok ? "PASS: конфиг читается, дефолты сохраняются\n"
                   : "FAIL: проблема с парсером конфига\n");
    return ok ? 0 : 1;
}