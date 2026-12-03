#pragma once

#include <glm/glm.hpp>

#include <map>
#include <string>

struct Settings;

// ---------------------------------------------------------------------------
// Config — чтение текстового конфига в формате INI.
//
// Формат (см. config/viewer.ini):
//   [секция]
//   ключ = значение        # строки с # или ; — комментарии
//
// Парсер самописный и крошечный — без внешних зависимостей, файл легко
// править руками. Отсутствующий файл или ключ = значение по умолчанию
// из Settings, поэтому программа работает и без конфига вовсе.
//
// Типы значений: число (float/int), bool (true/false/1/0), строка,
// вектор "x, y, z" (цвета, направления).
// ---------------------------------------------------------------------------
class Config {
public:
    // Загрузить файл. false = файла нет/не читается (это не ошибка:
    // будут использованы значения по умолчанию).
    bool load(const std::string& path);

    // Папка конфиг-файла: от неё разрешаются относительные пути (default_model).
    const std::string& dir() const { return dir_; }

    // Перенести найденные ключи в settings; отсутствующие не трогаются.
    void apply(Settings& s) const;

    // Типизированные getters с дефолтом (публичные — используются и тестом).
    std::string get_string(const std::string& section, const std::string& key,
                           const std::string& def) const;
    float get_float(const std::string& section, const std::string& key, float def) const;
    int get_int(const std::string& section, const std::string& key, int def) const;
    bool get_bool(const std::string& section, const std::string& key, bool def) const;
    glm::vec3 get_vec3(const std::string& section, const std::string& key,
                       const glm::vec3& def) const;

private:
    // секция → (ключ → строковое значение)
    std::map<std::string, std::map<std::string, std::string>> sections_;
    std::string dir_ = ".";
};