#include "file_manager_view.hpp"
#include "model.hpp"
#include "settings.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

namespace {

// Домашний каталог (fallback стартового): HOME, на Windows — USERPROFILE.
std::filesystem::path home_dir() {
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    if (!home) home = std::getenv("USERPROFILE");
#endif
    std::error_code ec;
    if (home && std::filesystem::is_directory(home, ec)) return home;
    return std::filesystem::current_path(ec);
}

}  // namespace

// ---------------------------------------------------------------------------
// CPU-часть: листинг каталога (без GL, тестируется отдельно)
// ---------------------------------------------------------------------------

std::vector<FileEntry> scan_model_dir(const std::string& dir) {
    std::vector<FileEntry> out;
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (ec) return out;   // каталог не существует/не читается — пустой список
    for (const auto& e : it) {
        const std::string name = e.path().filename().string();
        if (name.empty() || name[0] == '.') continue;   // скрытые записи пропускаем
        std::error_code ec2;
        if (e.is_directory(ec2)) {
            if (!ec2) out.push_back({name, true});
            continue;
        }
        // Файл: показываем только модели (расширение без учёта регистра).
        std::string ext = e.path().extension().string();
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj") {
            out.push_back({name, false});
        }
    }
    // Папки первыми, внутри групп — по алфавиту (регистр не важен).
    std::sort(out.begin(), out.end(), [](const FileEntry& a, const FileEntry& b) {
        if (a.is_dir != b.is_dir) return a.is_dir;
        std::string la = a.name, lb = b.name;
        for (char& ch : la) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        for (char& ch : lb) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return la < lb;
    });
    return out;
}

// ---------------------------------------------------------------------------
// Жизненный цикл
// ---------------------------------------------------------------------------

FileManagerView::FileManagerView(const Model& model, const Settings& settings,
                                 std::function<bool(const std::string&)> open_file)
    : model_(model), settings_(settings), open_file_(std::move(open_file)) {}

void FileManagerView::init(int fb_w, int fb_h) {
    (void)fb_w; (void)fb_h;
    // Список — через фабрику по panel.backend (тот же ключ, что у панели):
    // imgui (дефолт, кириллица) или gl (самописная графика, латиница).
    ui_ = create_file_list_ui(settings_);
    ui_->init();

    // Стартовый каталог: start_dir из конфига → папка текущей модели → домашняя.
    std::filesystem::path start;
    if (!settings_.fm_start_dir.empty()) {
        start = settings_.fm_start_dir;
    } else if (!model_.path.empty()) {
        start = std::filesystem::path(model_.path).parent_path();
    }
    std::error_code ec;
    if (start.empty() || !std::filesystem::is_directory(start, ec)) start = home_dir();
    enter_dir(start);
}

void FileManagerView::destroy() {
    if (ui_) ui_->destroy();
    ui_.reset();
    browser_ = FileBrowser{};
}

void FileManagerView::on_enter() {
    // Каталог/выбор сохраняются между переключениями; список перечитываем —
    // файлы на диске могли измениться, пока сцена была неактивна.
    std::error_code ec;
    while (!browser_.dir.empty() && !std::filesystem::is_directory(browser_.dir, ec) &&
           browser_.dir.has_parent_path()) {
        browser_.dir = browser_.dir.parent_path();   // каталог исчез — поднимаемся к живому
    }
    rebuild_entries();
    browser_.selected = std::clamp(browser_.selected, 0,
                                   std::max(static_cast<int>(browser_.entries.size()) - 1, 0));
    if (ui_) ui_->on_scene_enter();
}

void FileManagerView::on_exit() {
    // Состояние ввода списка сбросится при входе (on_scene_enter).
}

void FileManagerView::on_model_loaded() {
    // Менеджер не зависит от содержимого модели (стартовый каталог берётся
    // один раз в init). Загрузку выполняет ядро через колбэк open_file_.
}

// ---------------------------------------------------------------------------
// Браузер: каталоги, строки, активация
// ---------------------------------------------------------------------------

void FileManagerView::enter_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        set_status("OPEN FAILED");
        return;
    }
    browser_.dir = std::filesystem::absolute(dir, ec);
    browser_.selected = 0;
    browser_.scroll = 0;
    set_status("");
    rebuild_entries();
}

void FileManagerView::rebuild_entries() {
    browser_.entries.clear();
    // «..» — переход к родителю (у корня родителя нет).
    if (browser_.dir.has_parent_path()) browser_.entries.push_back({"..", true});
    for (FileEntry& e : scan_model_dir(browser_.dir.string())) {
        browser_.entries.push_back(std::move(e));
    }
}

void FileManagerView::activate(int index) {
    if (index < 0 || index >= static_cast<int>(browser_.entries.size())) return;
    const FileEntry e = browser_.entries[static_cast<size_t>(index)];  // копия: список перестроится
    if (e.name == "..") {
        enter_dir(browser_.dir.parent_path());
    } else if (e.is_dir) {
        enter_dir(browser_.dir / e.name);
    } else {
        // Запрос к ядру: успех → ядро само переключит в 3D-вид (load_model
        // уже вписал модель как по F). Неудача → остаёмся, статус внизу.
        if (!open_file_((browser_.dir / e.name).string())) set_status("OPEN FAILED");
    }
}

void FileManagerView::move_selection(int delta) {
    if (browser_.entries.empty()) return;
    browser_.selected = std::clamp(browser_.selected + delta, 0,
                                   static_cast<int>(browser_.entries.size()) - 1);
    // Прокрутку к выделению делает UI (у GL — своя раскладка, у ImGui — родная).
}

void FileManagerView::process_activate_request() {
    if (browser_.activate_request < 0) return;
    const int idx = browser_.activate_request;
    browser_.activate_request = -1;
    activate(idx);   // после успешной загрузки ядро может сменить сцену
}

void FileManagerView::set_status(const std::string& text) {
    browser_.status = text;
}

// ---------------------------------------------------------------------------
// Отрисовка и ввод
// ---------------------------------------------------------------------------

void FileManagerView::draw(int fb_w, int fb_h) {
    ui_->draw(browser_, settings_, fb_w, fb_h);
    process_activate_request();   // двойной клик ImGui обрабатывается внутри draw
}

std::string FileManagerView::title() const {
    // Заголовок окна — UTF-8: кириллица здесь отображается корректно.
    return "файл-менеджер: " + browser_.dir.string();
}

void FileManagerView::on_key(int key, int action, int mods) {
    (void)action; (void)mods;
    // Клавиши навигации — общие для обоих backend (логика сцены).
    if (key == GLFW_KEY_UP) move_selection(-1);
    else if (key == GLFW_KEY_DOWN) move_selection(1);
    else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) activate(browser_.selected);
    else if (key == GLFW_KEY_BACKSPACE) {
        if (browser_.dir.has_parent_path()) enter_dir(browser_.dir.parent_path());
    }
}

void FileManagerView::on_cursor(double x, double y, int fb_w, int fb_h) {
    ui_->on_cursor(browser_, x, y, fb_w, fb_h);
}

void FileManagerView::on_mouse_button(int button, int action, int mods,
                                      double x, double y, int fb_w, int fb_h) {
    (void)mods;
    ui_->on_mouse_button(browser_, button, action, x, y, fb_w, fb_h);
    process_activate_request();   // двойной клик GL-списка
}

void FileManagerView::on_scroll(double yoff, double x, double y, int fb_w, int fb_h) {
    (void)x; (void)y; (void)fb_w;
    ui_->on_scroll(browser_, yoff, fb_h);   // ImGui скроллит сам (no-op)
}