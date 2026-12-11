#include "config.hpp"
#include "settings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

// Убрать пробелы по краям строки (включая \r от Windows-переносов).
std::string trim(const std::string& s) {
    const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
    auto b = s.begin();
    while (b != s.end() && is_space(static_cast<unsigned char>(*b))) ++b;
    auto e = s.end();
    while (e != b && is_space(static_cast<unsigned char>(*(e - 1)))) --e;
    return std::string(b, e);
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

}  // namespace

bool Config::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;

    // Папка конфига — для относительных путей внутри него.
    const auto slash = path.find_last_of("/\\");
    dir_ = (slash == std::string::npos) ? "." : path.substr(0, slash);

    std::string line;
    std::string section;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;  // комментарий
        if (t.front() == '[' && t.back() == ']') {
            section = to_lower(trim(t.substr(1, t.size() - 2)));
            continue;
        }
        const auto eq = t.find('=');
        if (eq == std::string::npos || section.empty()) continue;  // мусор — пропускаем
        const std::string key = to_lower(trim(t.substr(0, eq)));
        const std::string value = trim(t.substr(eq + 1));
        if (!key.empty()) sections_[section][key] = value;
    }
    return true;
}

std::string Config::get_string(const std::string& section, const std::string& key,
                               const std::string& def) const {
    auto sec = sections_.find(to_lower(section));
    if (sec == sections_.end()) return def;
    auto it = sec->second.find(to_lower(key));
    return it == sec->second.end() ? def : it->second;
}

float Config::get_float(const std::string& section, const std::string& key, float def) const {
    const std::string s = get_string(section, key, "");
    if (s.empty()) return def;
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    return (end != s.c_str()) ? v : def;  // не число → дефолт
}

int Config::get_int(const std::string& section, const std::string& key, int def) const {
    return static_cast<int>(get_float(section, key, static_cast<float>(def)));
}

bool Config::get_bool(const std::string& section, const std::string& key, bool def) const {
    const std::string s = to_lower(get_string(section, key, ""));
    if (s == "true" || s == "1" || s == "yes" || s == "on") return true;
    if (s == "false" || s == "0" || s == "no" || s == "off") return false;
    return def;
}

glm::vec3 Config::get_vec3(const std::string& section, const std::string& key,
                           const glm::vec3& def) const {
    const std::string s = get_string(section, key, "");
    if (s.empty()) return def;
    glm::vec3 v;
    // Формат "x, y, z"; запятые обязательны, пробелы не важны.
    if (std::sscanf(s.c_str(), "%f , %f , %f", &v.x, &v.y, &v.z) == 3) return v;
    return def;
}

void Config::apply(Settings& s) const {
    // Каждый ключ читается с дефолтом = текущее значение settings:
    // отсутствующий ключ ничего не меняет.
    s.fit_on_start = get_bool("camera", "fit_on_start", s.fit_on_start);
    s.cam_distance = get_float("camera", "distance", s.cam_distance);
    s.cam_yaw = get_float("camera", "yaw", s.cam_yaw);
    s.cam_pitch = get_float("camera", "pitch", s.cam_pitch);
    s.cam_target = get_vec3("camera", "target", s.cam_target);
    s.focal_mm = get_float("camera", "focal_mm", s.focal_mm);
    s.fit_percent = get_float("camera", "fit_percent", s.fit_percent);

    s.key_dir = get_vec3("light", "key_dir", s.key_dir);
    s.fill_dir = get_vec3("light", "fill_dir", s.fill_dir);
    s.fill_intensity = get_float("light", "fill_intensity", s.fill_intensity);
    s.ambient = get_float("light", "ambient", s.ambient);
    s.specular = get_float("light", "specular", s.specular);
    s.shininess = get_float("light", "shininess", s.shininess);

    s.background = get_vec3("scene", "background", s.background);
    s.grid_size = get_float("scene", "grid_size", s.grid_size);
    s.grid_divisions = get_int("scene", "grid_divisions", s.grid_divisions);
    s.grid_color = get_vec3("scene", "grid_color", s.grid_color);
    s.show_grid = get_bool("scene", "show_grid", s.show_grid);
    s.show_stats = get_bool("scene", "show_stats", s.show_stats);
    // Режим вида: новый строковый ключ; старый scene.wireframe — только миграция.
    const std::string vm = to_lower(get_string("scene", "view_mode", ""));
    if (!vm.empty()) {
        s.view_mode = view_mode_from_string(vm, s.view_mode);
    } else if (get_bool("scene", "wireframe", false)) {
        s.view_mode = ViewMode::Wireframe;
    }

    s.ssao_radius = get_float("ssao", "radius", s.ssao_radius);
    s.ssao_bias = get_float("ssao", "bias", s.ssao_bias);
    s.ssao_intensity = get_float("ssao", "intensity", s.ssao_intensity);
    s.ssao_samples = std::clamp(get_int("ssao", "samples", s.ssao_samples), 1, 64);

    s.default_model = get_string("model", "default_model", s.default_model);

    s.anim_autoplay = get_bool("animation", "autoplay", s.anim_autoplay);
    s.anim_speed = get_float("animation", "speed", s.anim_speed);
    s.anim_loop = get_bool("animation", "loop", s.anim_loop);

    s.gizmo_size = get_int("gizmo", "size", s.gizmo_size);
    s.gizmo_margin = get_int("gizmo", "margin", s.gizmo_margin);
    s.gizmo_top_margin = get_int("gizmo", "top_margin", s.gizmo_top_margin);

    s.panel_backend = get_string("panel", "backend", s.panel_backend);
    s.bar_height = get_int("panel", "bar_height", s.bar_height);
    s.fill_min = get_float("panel", "fill_min", s.fill_min);
    s.fill_max = get_float("panel", "fill_max", s.fill_max);
    s.lens_min = get_float("panel", "lens_min", s.lens_min);
    s.lens_max = get_float("panel", "lens_max", s.lens_max);
    s.anim_bar_height = get_int("panel", "anim_bar_height", s.anim_bar_height);

    s.imgui_font_path = get_string("imgui", "font_path", s.imgui_font_path);
    s.imgui_font_size = get_float("imgui", "font_size", s.imgui_font_size);

    s.uv_background = get_vec3("uv", "background", s.uv_background);
    s.uv_line_color = get_vec3("uv", "line_color", s.uv_line_color);
    s.uv_out_color = get_vec3("uv", "out_color", s.uv_out_color);
    s.uv_flipped_color = get_vec3("uv", "flipped_color", s.uv_flipped_color);
    s.uv_fill_percent = get_float("uv", "fill_percent", s.uv_fill_percent);
}