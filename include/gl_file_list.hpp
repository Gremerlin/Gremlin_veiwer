#pragma once

#include "file_list_ui.hpp"
#include "shader.hpp"

#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// GlFileListUi — список файлов на самописном OpenGL (backend = "gl").
// Образец отрисовки — GlPanel: solid/textured квады, орто-проекция в пикселях,
// подписи растровым шрифтом font5x7 (ЗАГЛАВНАЯ ЛАТИНИЦА: кириллические имена
// отображаются пробелами; полный путь виден в заголовке окна, UTF-8).
//
// Мышь: собственный hit-test строк (клик — выбор, двойной клик —
// activate_request, колесо — прокрутка). Клавиши навигации обрабатывает сцена.
// ---------------------------------------------------------------------------
class GlFileListUi : public IFileListUi {
public:
    void init() override;
    void destroy() override;
    void draw(FileBrowser& b, const Settings& s, int fb_w, int fb_h) override;
    void on_scene_enter() override;
    void on_cursor(FileBrowser& b, double x, double y, int fb_w, int fb_h) override;
    void on_mouse_button(FileBrowser& b, int button, int action,
                         double x, double y, int fb_w, int fb_h) override;
    void on_scroll(FileBrowser& b, double yoff, int fb_h) override;

private:
    // Текстура подписи строки (кэш до смены содержимого/ширины окна).
    struct RowTex {
        GLuint tex = 0;
        int tw = 0, th = 0;
    };

    void rebuild_textures(const FileBrowser& b, const Settings& s, int fb_w);
    void clear_textures();
    void rebuild_status_tex(const std::string& status);
    int row_at(const FileBrowser& b, double x, double y, int fb_w, int fb_h) const;
    int visible_rows(int fb_h) const;
    void clamp_scroll(FileBrowser& b, int fb_h) const;

    Shader solid_;
    Shader text_;
    GLuint quad_vao_ = 0, quad_vbo_ = 0;   // unit-quad [0,1]² (pos+uv)

    // Кэш подписей: пересоздаём при смене каталога/списка/ширины окна.
    std::vector<RowTex> rows_;
    std::string signature_;      // отпечаток dir+entries+ширины
    GLuint path_tex_ = 0;  int path_w_ = 0, path_h_ = 0;
    GLuint hint_tex_ = 0;  int hint_w_ = 0, hint_h_ = 0;
    GLuint status_tex_ = 0; int status_w_ = 0, status_h_ = 0;
    std::string status_cached_;

    int hover_ = -1;               // строка под курсором
    double last_click_time_ = 0.0; // двойной клик
    int last_click_row_ = -1;
};