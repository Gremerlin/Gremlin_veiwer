// Оффлайн-тест ассоциаций файлов (без OpenGL и без записи в систему):
// генерация .desktop/MIME-пакета, экранирование Exec, чистка mimeapps.list,
// состояние регистрации на tmp-базе (XDG_DATA_HOME подменяется на каталог).
#include "desktop_integration.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    bool ok = true;
    const auto has = [](const std::string& text, const std::string& sub) {
        return text.find(sub) != std::string::npos;
    };

    // --- Генерация .desktop: Exec с %f, TryExec, все 7 MIME ---
    const std::string exe = "/opt/gremlin viewer/model-viewer";
    const std::string desktop = desktop_file_content(exe);
    ok = ok && has(desktop, "[Desktop Entry]");
    ok = ok && has(desktop, "Type=Application");
    ok = ok && has(desktop, "Exec=\"/opt/gremlin viewer/model-viewer\" %f");
    ok = ok && has(desktop, "TryExec=/opt/gremlin viewer/model-viewer");
    ok = ok && has(desktop, "Terminal=false");
    for (const auto& m : model_mime_types()) ok = ok && has(desktop, m + ";");

    // --- Экранирование аргумента Exec (правила Desktop Entry spec) ---
    ok = ok && quote_desktop_exec_arg("/путь с пробелом/вьювер") ==
               "\"/путь с пробелом/вьювер\"";
    ok = ok && quote_desktop_exec_arg("a\"b") == "\"a\\\"b\"";
    ok = ok && quote_desktop_exec_arg("a\\b") == "\"a\\\\b\"";
    ok = ok && quote_desktop_exec_arg("a$b") == "\"a\\$b\"";
    ok = ok && quote_desktop_exec_arg("a`b") == "\"a\\`b\"";

    // --- Список MIME: ровно 7, стандартные + свои ---
    const auto& mimes = model_mime_types();
    ok = ok && mimes.size() == 7;
    ok = ok && mimes[0] == "model/obj" && mimes[1] == "model/gltf+json" &&
               mimes[2] == "model/gltf-binary" && mimes[3] == "model/stl" &&
               mimes[4] == "model/vnd.collada+xml" && mimes[5] == "application/x-fbx" &&
               mimes[6] == "application/x-ply";

    // --- MIME-пакет: только нестандартные типы, стандартных нет ---
    const std::string xml = mime_package_xml();
    ok = ok && has(xml, "model/vnd.collada+xml") && has(xml, "*.dae");
    ok = ok && has(xml, "application/x-fbx") && has(xml, "*.fbx");
    ok = ok && has(xml, "application/x-ply") && has(xml, "*.ply");
    ok = ok && !has(xml, "model/obj") && !has(xml, "model/gltf-binary") &&
               !has(xml, "model/stl");

    // --- Чистка mimeapps.list: наши записи убраны, чужие сохранены ---
    const std::string mimeapps =
        "[Default Applications]\n"
        "model/gltf-binary=gremlin-viewer.desktop;\n"
        "text/plain=other-editor.desktop;\n"
        "[Added Associations]\n"
        "model/obj=other-viewer.desktop;gremlin-viewer.desktop;\n"
        "application/x-fbx=gremlin-viewer.desktop;\n";
    const std::string cleaned = remove_desktop_from_mimeapps(mimeapps, "gremlin-viewer.desktop");
    ok = ok && !has(cleaned, "gremlin-viewer.desktop");
    ok = ok && has(cleaned, "text/plain=other-editor.desktop;");
    ok = ok && has(cleaned, "model/obj=other-viewer.desktop;");
    ok = ok && has(cleaned, "[Default Applications]") && has(cleaned, "[Added Associations]");
    ok = ok && !has(cleaned, "application/x-fbx=");  // список опустел — строка удалена
    // Без наших строк и пустой текст — без изменений.
    ok = ok && remove_desktop_from_mimeapps(mimeapps, "someone-else.desktop") == mimeapps;
    ok = ok && remove_desktop_from_mimeapps("", "gremlin-viewer.desktop").empty();

    // --- Прямая запись дефолтов в mimeapps.list (вместо 7 запусков xdg-mime) ---
    // Пустой файл: секция создаётся, все 7 типов прописаны.
    const std::string fresh = set_desktop_defaults_in_mimeapps("", model_mime_types(),
                                                               "gremlin-viewer.desktop");
    ok = ok && has(fresh, "[Default Applications]");
    for (const auto& m : model_mime_types())
        ok = ok && has(fresh, m + "=gremlin-viewer.desktop;");
    // Чужой дефолт нашего типа заменяется, чужие строки и секции сохраняются;
    // новые типы добавляются ВНУТРЬ [Default Applications], не в чужую секцию.
    const std::string existing =
        "[Default Applications]\n"
        "model/gltf-binary=other-viewer.desktop;\n"
        "text/plain=editor.desktop;\n"
        "[Added Associations]\n"
        "model/obj=foo.desktop;\n";
    const std::string merged = set_desktop_defaults_in_mimeapps(existing, model_mime_types(),
                                                                "gremlin-viewer.desktop");
    ok = ok && has(merged, "model/gltf-binary=gremlin-viewer.desktop;");
    ok = ok && !has(merged, "other-viewer.desktop");
    ok = ok && has(merged, "text/plain=editor.desktop;");
    ok = ok && has(merged, "[Added Associations]") && has(merged, "model/obj=foo.desktop;");
    ok = ok && merged.find("model/obj=gremlin-viewer.desktop;") <
               merged.find("[Added Associations]");
    // Идемпотентность: повторная запись ничего не меняет.
    ok = ok && set_desktop_defaults_in_mimeapps(merged, model_mime_types(),
                                                "gremlin-viewer.desktop") == merged;
    // Чистка после записи убирает все наши строки, чужие остаются.
    const std::string removed = remove_desktop_from_mimeapps(merged, "gremlin-viewer.desktop");
    ok = ok && !has(removed, "gremlin-viewer.desktop");
    ok = ok && has(removed, "text/plain=editor.desktop;") && has(removed, "model/obj=foo.desktop;");

    // --- executable_path: абсолютный путь существующего файла ---
    const std::string self = executable_path();
    ok = ok && !self.empty() && self[0] == '/' && fs::exists(self);

    // --- state() на tmp-базе: None → Stale (чужой Exec) → Current (наш exe) ---
    // Регистрация в системе НЕ выполняется: подменяем XDG_DATA_HOME на tmp.
    const fs::path tmp = fs::temp_directory_path() /
                         ("gv_assoc_test_" + std::to_string(::getpid()));
    fs::create_directories(tmp / "applications");
    ::setenv("XDG_DATA_HOME", tmp.c_str(), 1);
    {
        auto di = create_desktop_integration();
        ok = ok && di->state() == AssocState::None;
        const fs::path dp = tmp / "applications" / "gremlin-viewer.desktop";
        { std::ofstream out(dp); out << desktop_file_content("/старое/место/model-viewer"); }
        ok = ok && di->state() == AssocState::Stale;
        { std::ofstream out(dp); out << desktop_file_content(self); }
        ok = ok && di->state() == AssocState::Current;
    }
    ::unsetenv("XDG_DATA_HOME");
    fs::remove_all(tmp);

    std::printf(ok ? "PASS: ассоциации — генерация записей, чистка, состояние\n"
                   : "FAIL: проблема в desktop_integration\n");
    return ok ? 0 : 1;
}