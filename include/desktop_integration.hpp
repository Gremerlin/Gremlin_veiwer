#pragma once

#include <memory>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// DesktopIntegration — шов «ассоциации файлов с программой» в системе.
//
// Зачем: портативная программа без установщика должна уметь сама прописать
// себя обработчиком файлов моделей (двойной клик по .glb/.fbx/... запускает
// вьювер с этим файлом), а также отменить регистрацию и вычистить следы.
// Панель показывает диалог, ядро о регистрации не знает.
//
// Кроссплатформенность: интерфейс и фабрика не зависят от ОС. Реализация
// выбирается в create_desktop_integration() — сейчас LinuxDesktopIntegration
// (.desktop + MIME-пакет + прямая запись дефолтов в mimeapps.list +
// update-desktop-database, всё per-user в ~/.local/share и ~/.config, без sudo).
// База MIME намеренно НЕ пересобирается (решение пользователя):
// update-mime-database парсит все чужие пакеты и перезаписывает сотни файлов
// (десятки секунд на HDD). Пакет кладётся/удаляется по имени; его типы
// подхватываются при следующей штатной пересборке базы системой/приложениями.
// Windows-реализация добавляется позже за тем же швом, UI не меняется:
//   HKCU\Software\Classes: ProgID + shell\open\command = "exe" "%1",
//   расширение → ProgID, Capabilities/RegisteredApplications для списка
//   «Приложения по умолчанию», SHChangeNotify после изменений.
//   Нюанс Win10/11: выбор пользователя защищён UserChoice-хэшем — молча
//   стать дефолтом нельзя, программа лишь регистрирует себя кандидатом.
//
// Портативность: в записи хранится абсолютный путь exe. Перенесли программу —
// state() вернёт Stale, диалог предложит перерегистрацию (перезапись записи).
// ---------------------------------------------------------------------------

// Состояние регистрации для диалога (три состояния + итог действия).
enum class AssocState {
    None,     // записи нет
    Current,  // зарегистрировано, Exec указывает на текущий exe
    Stale,    // запись есть, но путь устарел (программу перенесли)
};

// --- Чистые функции (без сайд-эффектов, тестируются без GL) ---

// Абсолютный путь текущего исполняемого файла (readlink /proc/self/exe).
// Пустая строка при неудаче. Используется и ядром (поиск конфига рядом с exe).
std::string executable_path();

// Экранирование аргумента Exec по правилам Desktop Entry spec:
// всегда двойные кавычки, внутри \ " $ ` экранируются обратным слэшем.
std::string quote_desktop_exec_arg(const std::string& path);

// Содержимое .desktop-файла для данного exe (Exec с %f — один локальный файл,
// TryExec скрывает запись из меню, если exe перенесли).
std::string desktop_file_content(const std::string& exe_path);

// XML пакета MIME для форматов, которых нет в системной shared-mime-info
// (fbx/ply/dae). Стандартные типы (obj/gltf/glb/stl) НЕ переобъявляем.
std::string mime_package_xml();

// MIME-типы файлов моделей (7 шт., порядок фиксирован):
// obj, gltf, glb, stl — стандартные; dae/fbx/ply — из своего пакета.
const std::vector<std::string>& model_mime_types();

// Вычистить упоминания нашего desktop-файла из текста mimeapps.list:
// убрать его из списков приложений (секции [Default Applications] и
// [Added Associations]); строка с опустевшим списком удаляется целиком.
// Чужие записи и структура файла сохраняются.
std::string remove_desktop_from_mimeapps(const std::string& content,
                                         const std::string& desktop_name);

// Прописать наш desktop-файл дефолтом для перечисленных MIME-типов в тексте
// mimeapps.list (секция [Default Applications]): существующие строки этих
// типов заменяются, отсутствующие добавляются, секция создаётся при нужде.
// Чужие типы/секции сохраняются. Прямая запись заменяет 7 медленных запусков
// shell-скрипта xdg-mime (он делает то же самое, но по одному типу за вызов).
std::string set_desktop_defaults_in_mimeapps(const std::string& content,
                                             const std::vector<std::string>& mimes,
                                             const std::string& desktop_name);

// ---------------------------------------------------------------------------
// IDesktopIntegration — интерфейс регистрации (сайд-эффекты: файлы в
// ~/.local/share и ~/.config, запуск системных утилит). Ошибки каждого шага
// возвращаются русским текстом для показа в диалоге.
// ---------------------------------------------------------------------------
class IDesktopIntegration {
public:
    virtual ~IDesktopIntegration() = default;

    // Текущее состояние регистрации (для выбора экрана диалога).
    virtual AssocState state() const = 0;

    // Зарегистрировать ассоциации per-user (повторный вызов перезаписывает
    // запись — перерегистрация после переноса программы). false + error.
    virtual bool register_associations(std::string& error) = 0;

    // Отменить ассоциации и вычистить следы (идемпотентно: отсутствие
    // записей не ошибка). false + error.
    virtual bool unregister_associations(std::string& error) = 0;
};

// Фабрика: единственное место выбора реализации по ОС (сейчас Linux).
std::unique_ptr<IDesktopIntegration> create_desktop_integration();