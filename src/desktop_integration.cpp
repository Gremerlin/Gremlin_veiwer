#include "desktop_integration.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace fs = std::filesystem;

namespace {

// Имена наших записей в системе (по ним же чистим следы при отмене).
const char* kDesktopName = "gremlin-viewer.desktop";
const char* kMimePackage = "gremlin-viewer.xml";

// База per-user данных: XDG_DATA_HOME или ~/.local/share ("" если HOME нет).
std::string default_data_home() {
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return x;
    if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/.local/share";
    return "";
}

// База per-user конфигов: XDG_CONFIG_HOME или ~/.config ("" если HOME нет).
std::string default_config_home() {
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) return x;
    if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/.config";
    return "";
}

// Запуск системной утилиты без shell: posix_spawnp + waitpid. Аргументы
// передаются массивом — пробелы/кириллица/кавычки в путях безопасны.
// НЕ fork+exec: процесс приложения многопоточный (нити Mesa/GLib/GTK),
// fork там может зависнуть на atfork-хендлерах, а любая аллокация в ребёнке
// до exec — на malloc-локе, захваченном другой нитью (вечный waitpid).
// posix_spawnp (clone CLONE_VM|CLONE_VFORK) не выполняет atfork-хендлеры и
// не аллоцирует в ребёнке; argv готовим здесь, в родителе.
bool run_tool(const std::vector<std::string>& args, std::string& error) {
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int rc = posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ);
    if (rc != 0) {
        error = rc == ENOENT ? "утилита " + args[0] + " не найдена в системе"
                             : "не удалось запустить " + args[0] + " (" + std::strerror(rc) + ")";
        return false;
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            error = "не удалось дождаться " + args[0] + " (waitpid)";
            return false;
        }
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return true;
    error = "утилита " + args[0] + " завершилась с ошибкой (код " +
            std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : -1) + ")";
    return false;
}

// Запись файла с проверкой; error — русский текст с путём.
bool write_file(const std::string& path, const std::string& content, std::string& error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "не удалось записать " + path;
        return false;
    }
    out << content;
    out.close();
    if (!out) {
        error = "не удалось записать " + path;
        return false;
    }
    return true;
}

// Чтение файла целиком; false если файла нет/не читается.
bool read_file(const std::string& path, std::string& content) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    content = ss.str();
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Чистые функции
// ---------------------------------------------------------------------------

std::string executable_path() {
    // readlink не добавляет '\0' и обрезает длинный путь — растим буфер,
    // пока результат не поместится целиком.
    std::string buf(256, '\0');
    while (true) {
        const ssize_t n = ::readlink("/proc/self/exe", buf.data(), buf.size());
        if (n < 0) return "";
        if (static_cast<size_t>(n) < buf.size()) {
            buf.resize(static_cast<size_t>(n));
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::string quote_desktop_exec_arg(const std::string& path) {
    std::string out = "\"";
    for (const char c : path) {
        if (c == '\\' || c == '"' || c == '$' || c == '`') out += '\\';
        out += c;
    }
    out += '"';
    return out;
}

const std::vector<std::string>& model_mime_types() {
    static const std::vector<std::string> types = {
        "model/obj",
        "model/gltf+json",
        "model/gltf-binary",
        "model/stl",
        "model/vnd.collada+xml",
        "application/x-fbx",
        "application/x-ply",
    };
    return types;
}

std::string desktop_file_content(const std::string& exe_path) {
    std::string s;
    s += "[Desktop Entry]\n";
    s += "Type=Application\n";
    s += "Name=Gremlin Viewer\n";
    s += "Comment=Просмотр 3D-моделей: OBJ, glTF/GLB, FBX, STL, PLY, DAE\n";
    // %f — один локальный файл: его получает argv[1] (Application::init_scene).
    s += "Exec=" + quote_desktop_exec_arg(exe_path) + " %f\n";
    s += "TryExec=" + exe_path + "\n";
    s += "Terminal=false\n";
    s += "Categories=Graphics;3DGraphics;Viewer;\n";
    s += "MimeType=";
    for (const auto& m : model_mime_types()) s += m + ";";
    s += "\n";
    s += "StartupNotify=true\n";
    return s;
}

std::string mime_package_xml() {
    // Только типы, которых нет в системной shared-mime-info: свой per-user
    // пакет не конфликтует с системной базой (стандартные не переобъявляем).
    return
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
        "  <mime-type type=\"model/vnd.collada+xml\">\n"
        "    <comment>COLLADA model</comment>\n"
        "    <glob pattern=\"*.dae\"/>\n"
        "  </mime-type>\n"
        "  <mime-type type=\"application/x-fbx\">\n"
        "    <comment>FBX model</comment>\n"
        "    <glob pattern=\"*.fbx\"/>\n"
        "  </mime-type>\n"
        "  <mime-type type=\"application/x-ply\">\n"
        "    <comment>PLY model</comment>\n"
        "    <glob pattern=\"*.ply\"/>\n"
        "  </mime-type>\n"
        "</mime-info>\n";
}

std::string remove_desktop_from_mimeapps(const std::string& content,
                                         const std::string& desktop_name) {
    std::istringstream in(content);
    std::string line;
    std::string out;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        // Комментарии не трогаем; строки без нашего имени — как есть.
        if (eq != std::string::npos && !line.empty() && line[0] != '#' &&
            line.find(desktop_name) != std::string::npos) {
            const std::string key = line.substr(0, eq);
            std::string value = line.substr(eq + 1);
            const bool cr = !value.empty() && value.back() == '\r';
            if (cr) value.pop_back();
            // Пересобираем список приложений без нашего desktop-файла.
            std::string kept;
            size_t pos = 0;
            while (pos <= value.size()) {
                const size_t semi = value.find(';', pos);
                const std::string tok = value.substr(
                    pos, semi == std::string::npos ? std::string::npos : semi - pos);
                if (!tok.empty() && tok != desktop_name) kept += tok + ";";
                if (semi == std::string::npos) break;
                pos = semi + 1;
            }
            if (kept.empty()) continue;  // список опустел — строку удаляем
            line = key + "=" + kept + (cr ? "\r" : "");
        }
        out += line + "\n";
    }
    // Сохраняем отсутствие завершающего перевода строки, если его не было.
    if (!content.empty() && content.back() != '\n' && !out.empty()) out.pop_back();
    return out;
}

std::string set_desktop_defaults_in_mimeapps(const std::string& content,
                                             const std::vector<std::string>& mimes,
                                             const std::string& desktop_name) {
    std::vector<std::string> lines;
    {
        std::istringstream in(content);
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
    }
    const std::string kSection = "[Default Applications]";
    const auto stripped = [](std::string s) {
        if (!s.empty() && s.back() == '\r') s.pop_back();
        return s;
    };
    // Ищем секцию дефолтов и её границу (следующий заголовок или конец файла).
    size_t sec = lines.size();
    for (size_t i = 0; i < lines.size(); ++i)
        if (stripped(lines[i]) == kSection) { sec = i; break; }
    size_t end = lines.size();
    if (sec < lines.size()) {
        for (size_t i = sec + 1; i < lines.size(); ++i) {
            const std::string t = stripped(lines[i]);
            if (!t.empty() && t[0] == '[') { end = i; break; }
        }
    }
    // Заменяем дефолты наших типов; помечаем, какие уже есть в секции.
    std::vector<bool> done(mimes.size(), false);
    for (size_t i = sec + 1; i < end; ++i) {
        const size_t eq = lines[i].find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lines[i].substr(0, eq);
        for (size_t m = 0; m < mimes.size(); ++m) {
            if (key == mimes[m]) {
                const bool cr = !lines[i].empty() && lines[i].back() == '\r';
                lines[i] = key + "=" + desktop_name + ";" + (cr ? "\r" : "");
                done[m] = true;
            }
        }
    }
    // Отсутствующие типы добавляем в конец секции (секцию создаём при нужде).
    std::vector<std::string> add;
    for (size_t m = 0; m < mimes.size(); ++m)
        if (!done[m]) add.push_back(mimes[m] + "=" + desktop_name + ";");
    if (!add.empty()) {
        if (sec == lines.size()) {
            lines.push_back(kSection);
            end = lines.size();
        }
        lines.insert(lines.begin() + static_cast<long>(end), add.begin(), add.end());
    }
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    if (!content.empty() && content.back() != '\n' && !out.empty()) out.pop_back();
    return out;
}

// ---------------------------------------------------------------------------
// LinuxDesktopIntegration — реализация шва для Linux (per-user, без sudo).
// ---------------------------------------------------------------------------

namespace {

class LinuxDesktopIntegration : public IDesktopIntegration {
public:
    // data_home пуст → XDG_DATA_HOME или ~/.local/share; параметр нужен
    // для изоляции в тестах (tmp-каталог вместо реальной системы).
    explicit LinuxDesktopIntegration(std::string data_home = "")
        : data_(data_home.empty() ? default_data_home() : std::move(data_home)) {}

    AssocState state() const override {
        std::string content;
        if (!read_file(desktop_path(), content)) return AssocState::None;
        const std::string exe = executable_path();
        if (!exe.empty() &&
            content.find("Exec=" + quote_desktop_exec_arg(exe) + " %f") != std::string::npos)
            return AssocState::Current;
        return AssocState::Stale;
    }

    bool register_associations(std::string& error) override {
        if (data_.empty()) {
            error = "не определён домашний каталог (HOME)";
            return false;
        }
        const std::string exe = executable_path();
        if (exe.empty()) {
            error = "не удалось определить путь программы";
            return false;
        }
        if (exe.find('\n') != std::string::npos || exe.find('\r') != std::string::npos) {
            error = "путь программы содержит перевод строки — регистрация невозможна";
            return false;
        }
        std::error_code ec;
        fs::create_directories(data_ + "/applications", ec);
        if (ec) {
            error = "не удалось создать " + data_ + "/applications: " + ec.message();
            return false;
        }
        fs::create_directories(data_ + "/mime/packages", ec);
        if (ec) {
            error = "не удалось создать " + data_ + "/mime/packages: " + ec.message();
            return false;
        }
        if (!write_file(desktop_path(), desktop_file_content(exe), error)) return false;
        // MIME-пакет просто кладём/перезаписываем по имени. Базу НЕ пересобираем
        // (решение пользователя): update-mime-database парсит ВСЕ чужие пакеты
        // и перезаписывает сотни файлов — десятки секунд на HDD. Типы из пакета
        // попадают в скомпилированную базу при её следующей штатной пересборке.
        if (!write_file(mime_package_path(), mime_package_xml(), error)) return false;
        // Дефолты пишем сами одним заходом: xdg-mime — медленный shell-скрипт
        // на каждый тип (7 запусков = секунды), а делает он ту же правку INI.
        const std::string cfg = default_config_home();
        if (cfg.empty()) {
            error = "не определён домашний каталог (HOME)";
            return false;
        }
        fs::create_directories(cfg, ec);
        if (ec) {
            error = "не удалось создать " + cfg + ": " + ec.message();
            return false;
        }
        const std::string mimeapps_path = cfg + "/mimeapps.list";
        std::string content;
        read_file(mimeapps_path, content);   // файла нет — пустое содержимое
        if (!write_file(mimeapps_path,
                        set_desktop_defaults_in_mimeapps(content, model_mime_types(), kDesktopName),
                        error))
            return false;
        if (!run_tool({"update-desktop-database", data_ + "/applications"}, error)) return false;
        return true;
    }

    bool unregister_associations(std::string& error) override {
        if (data_.empty()) return true;  // регистрировать было некуда
        std::error_code ec;
        const bool had_desktop = fs::remove(desktop_path(), ec);  // нет файла — не ошибка
        fs::remove(mime_package_path(), ec);   // пакет просто удаляем по имени
        clean_mimeapps(error);
        // Базу MIME не пересобираем (см. register_associations). Кэш приложений
        // обновляем только если наш .desktop реально удалён.
        if (had_desktop && fs::exists(data_ + "/applications", ec) &&
            !run_tool({"update-desktop-database", data_ + "/applications"}, error))
            return false;
        return true;
    }

private:
    std::string desktop_path() const { return data_ + "/applications/" + kDesktopName; }
    std::string mime_package_path() const { return data_ + "/mime/packages/" + kMimePackage; }

    // Вычистить наши строки из mimeapps.list и DE-специфичных *-mimeapps.list
    // (xdg-mime мог писать в любой из них). Чужие записи сохраняются.
    void clean_mimeapps(std::string& error) {
        const std::string cfg = default_config_home();
        std::error_code ec;
        if (cfg.empty() || !fs::is_directory(cfg, ec)) return;
        for (const auto& entry : fs::directory_iterator(cfg, ec)) {
            const std::string name = entry.path().filename().string();
            const bool mimeapps = name == "mimeapps.list" ||
                (name.size() > 12 && name.compare(name.size() - 12, 12, "-mimeapps.list") == 0);
            if (!mimeapps) continue;
            std::string content;
            if (!read_file(entry.path().string(), content)) continue;
            const std::string cleaned = remove_desktop_from_mimeapps(content, kDesktopName);
            if (cleaned != content) write_file(entry.path().string(), cleaned, error);
        }
    }

    std::string data_;  // база per-user данных (~/.local/share)
};

}  // namespace

std::unique_ptr<IDesktopIntegration> create_desktop_integration() {
    // Выбор ОС — здесь. Windows-реализация (реестр HKCU) добавляется позже
    // отдельной веткой; интерфейс и UI при этом не меняются.
    return std::make_unique<LinuxDesktopIntegration>();
}