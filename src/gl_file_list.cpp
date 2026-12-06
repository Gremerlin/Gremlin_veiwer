#include "gl_file_list.hpp"
#include "font.hpp"
#include "settings.hpp"
#include "shader_sources.hpp"

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>

namespace {

// Раскладка (пиксели): заголовок-путь сверху, список строк, подсказка снизу.
constexpr float kHeaderH = 40.0f;   // высота заголовка
constexpr float kRowH = 24.0f;      // высота строки списка
constexpr float kFooterH = 28.0f;   // полоса подсказки/статуса снизу
constexpr float kPadX = 16.0f;      // отступ слева/справа
constexpr int kScale = 2;           // масштаб font5x7: глиф 10×14, шаг 12 px
constexpr float kTextH = 18.0f;     // высота квада подписи (9 px × scale)

// Привести строку к верхнему регистру (шрифт font5x7 — только заглавные).
std::string to_upper(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

// Обрезать подпись под max_chars символов: имя файла — с хвостом «..»,
// путь — с головой «..» (важен конец пути: имя текущего каталога).
std::string fit_name(const std::string& s, int max_chars) {
    if (static_cast<int>(s.size()) <= max_chars) return s;
    return s.substr(0, static_cast<size_t>(std::max(max_chars - 2, 1))) + "..";
}
std::string fit_path(const std::string& s, int max_chars) {
    if (static_cast<int>(s.size()) <= max_chars) return s;
    return ".." + s.substr(s.size() - static_cast<size_t>(std::max(max_chars - 2, 1)));
}

// Сколько символов влезает в окно при текущей ширине (шаг глифа 6×scale px).
int max_chars(int fb_w) {
    return std::max((fb_w - static_cast<int>(2 * kPadX) - 16) / (6 * kScale), 8);
}

// Прямоугольник в пикселях (орто-проекция): unit-quad → (x,y,w,h).
void draw_rect(const Shader& solid, const glm::mat4& proj,
               float x, float y, float w, float h, const glm::vec4& color) {
    const glm::mat4 mvp = proj * glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) *
                          glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f));
    solid.use();
    solid.set_mat4("uMVP", mvp);
    glUniform4fv(glGetUniformLocation(solid.id, "uColor"), 1, &color[0]);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

// Подпись-текстура в пикселях: ширина из пропорций текстуры (без искажения).
void draw_text(const Shader& text_shader, const glm::mat4& proj,
               GLuint tex, int tw, int th, float x, float y, float h) {
    if (!tex) return;
    const float w = h * static_cast<float>(tw) / static_cast<float>(th);
    const glm::mat4 mvp = proj * glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) *
                          glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f));
    text_shader.use();
    text_shader.set_mat4("uMVP", mvp);
    text_shader.set_int("uTex", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

}  // namespace

// ---------------------------------------------------------------------------
// Жизненный цикл
// ---------------------------------------------------------------------------

void GlFileListUi::init() {
    solid_ = Shader(kSolidVS, kSolidFS);
    text_ = Shader(kTexturedVS, kTexturedFS);

    // Unit-quad [0,1]² (позиция + UV) — как у GlPanel: все прямоугольники
    // и подписи рисуются им, растянутым матрицей в нужные пиксели.
    const float verts[] = {
        0,0,0, 0,1,  1,0,0, 1,1,  1,1,0, 1,0,
        0,0,0, 0,1,  1,1,0, 1,0,  0,1,0, 0,0,
    };
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);

    // Подсказка снизу (статична; шрифт — заглавная латиница).
    hint_tex_ = font5x7::make_text_texture("ENTER OPEN / BACKSPACE UP / O BACK",
                                           glm::vec3(0.55f, 0.56f, 0.58f), kScale,
                                           hint_w_, hint_h_);
}

void GlFileListUi::destroy() {
    clear_textures();
    if (path_tex_) glDeleteTextures(1, &path_tex_);
    if (hint_tex_) glDeleteTextures(1, &hint_tex_);
    if (status_tex_) glDeleteTextures(1, &status_tex_);
    path_tex_ = hint_tex_ = status_tex_ = 0;
    status_cached_.clear();
    signature_.clear();
    if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
    if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
    quad_vao_ = quad_vbo_ = 0;
}

void GlFileListUi::on_scene_enter() {
    hover_ = -1;
    last_click_row_ = -1;
}

// ---------------------------------------------------------------------------
// Кэш подписей
// ---------------------------------------------------------------------------

void GlFileListUi::clear_textures() {
    for (RowTex& r : rows_) {
        if (r.tex) glDeleteTextures(1, &r.tex);
    }
    rows_.clear();
}

void GlFileListUi::rebuild_textures(const FileBrowser& b, const Settings& s, int fb_w) {
    clear_textures();
    const int mc = max_chars(fb_w);
    rows_.reserve(b.entries.size());
    for (const FileEntry& e : b.entries) {
        RowTex r;
        // Папки помечаем хвостовым «/» — визуальный признак каталога.
        const std::string label = e.name + (e.is_dir && e.name != ".." ? "/" : "");
        const glm::vec3 color = e.is_dir ? s.fm_dir_color : s.fm_text_color;
        r.tex = font5x7::make_text_texture(fit_name(to_upper(label), mc).c_str(),
                                           color, kScale, r.tw, r.th);
        rows_.push_back(r);
    }
    if (path_tex_) glDeleteTextures(1, &path_tex_);
    const std::string p = fit_path(to_upper(b.dir.string()), mc);
    path_tex_ = font5x7::make_text_texture(p.c_str(), s.fm_text_color, kScale,
                                           path_w_, path_h_);
}

void GlFileListUi::rebuild_status_tex(const std::string& status) {
    if (status_cached_ == status) return;
    status_cached_ = status;
    if (status_tex_) glDeleteTextures(1, &status_tex_);
    status_tex_ = 0;
    if (!status_cached_.empty()) {
        status_tex_ = font5x7::make_text_texture(status_cached_.c_str(),
                                                 glm::vec3(0.91f, 0.26f, 0.35f), kScale,
                                                 status_w_, status_h_);
    }
}

// ---------------------------------------------------------------------------
// Геометрия списка
// ---------------------------------------------------------------------------

int GlFileListUi::visible_rows(int fb_h) const {
    return std::max(static_cast<int>((static_cast<float>(fb_h) - kHeaderH - kFooterH) / kRowH), 1);
}

void GlFileListUi::clamp_scroll(FileBrowser& b, int fb_h) const {
    const int max_scroll = std::max(static_cast<int>(b.entries.size()) - visible_rows(fb_h), 0);
    b.scroll = std::clamp(b.scroll, 0, max_scroll);
}

int GlFileListUi::row_at(const FileBrowser& b, double x, double y, int fb_w, int fb_h) const {
    (void)x;   // строки во всю ширину окна
    if (y < kHeaderH || y > static_cast<double>(fb_h) - kFooterH) return -1;
    const int idx = b.scroll + static_cast<int>((y - kHeaderH) / kRowH);
    if (idx < 0 || idx >= static_cast<int>(b.entries.size())) return -1;
    return idx;
}

// ---------------------------------------------------------------------------
// Отрисовка
// ---------------------------------------------------------------------------

void GlFileListUi::draw(FileBrowser& b, const Settings& s, int fb_w, int fb_h) {
    // Отпечаток содержимого: каталог + имена/типы строк + ширина окна.
    // Изменился — пересоздать текстуры подписей (обрезка под ширину).
    std::string sig = b.dir.string();
    sig += '\n';
    sig += std::to_string(fb_w);
    for (const FileEntry& e : b.entries) {
        sig += e.name;
        sig += e.is_dir ? 'D' : 'F';
    }
    if (sig != signature_) {
        signature_ = sig;
        rebuild_textures(b, s, fb_w);
    }
    rebuild_status_tex(b.status);

    // Выделение всегда видно: подкручиваем список к выделенной строке.
    const int vis = visible_rows(fb_h);
    if (b.selected < b.scroll) b.scroll = b.selected;
    else if (b.selected >= b.scroll + vis) b.scroll = b.selected - vis + 1;
    clamp_scroll(b, fb_h);

    glClearColor(s.fm_background.r, s.fm_background.g, s.fm_background.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Орто-проекция «в пикселях»: (0,0) — левый нижний угол (как у GlPanel).
    const glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(fb_w),
                                      0.0f, static_cast<float>(fb_h), -1.0f, 1.0f);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(quad_vao_);

    // Заголовок: текущий путь + разделитель.
    draw_text(text_, proj, path_tex_, path_w_, path_h_, kPadX,
              static_cast<float>(fb_h) - 30.0f, kTextH);
    draw_rect(solid_, proj, 0.0f, static_cast<float>(fb_h) - kHeaderH,
              static_cast<float>(fb_w), 1.0f, glm::vec4(0.28f, 0.29f, 0.31f, 1.0f));

    // Строки списка: полоса выделения/под курсором + подпись.
    const int last = std::min(b.scroll + vis, static_cast<int>(b.entries.size()));
    for (int i = b.scroll; i < last; ++i) {
        const RowTex& r = rows_[static_cast<size_t>(i)];
        // GLFW y вниз → GL y вверх: верх строки в GL-координатах.
        const float top = static_cast<float>(fb_h) - kHeaderH -
                          static_cast<float>(i - b.scroll) * kRowH;
        const float y = top - kRowH;
        if (i == b.selected) {
            draw_rect(solid_, proj, 8.0f, y + 1.0f, static_cast<float>(fb_w) - 16.0f,
                      kRowH - 2.0f, glm::vec4(s.fm_select_color, 0.45f));
        } else if (i == hover_) {
            draw_rect(solid_, proj, 8.0f, y + 1.0f, static_cast<float>(fb_w) - 16.0f,
                      kRowH - 2.0f, glm::vec4(1.0f, 1.0f, 1.0f, 0.06f));
        }
        draw_text(text_, proj, r.tex, r.tw, r.th, kPadX + 8.0f,
                  y + (kRowH - kTextH) * 0.5f, kTextH);
    }

    // Подсказка снизу слева, статус (ошибка) — снизу справа.
    draw_text(text_, proj, hint_tex_, hint_w_, hint_h_, kPadX, 8.0f, kTextH);
    if (status_tex_) {
        const float w = kTextH * static_cast<float>(status_w_) / static_cast<float>(status_h_);
        draw_text(text_, proj, status_tex_, status_w_, status_h_,
                  static_cast<float>(fb_w) - kPadX - w, 8.0f, kTextH);
    }

    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

// ---------------------------------------------------------------------------
// Мышь (координаты GLFW, y вниз)
// ---------------------------------------------------------------------------

void GlFileListUi::on_cursor(FileBrowser& b, double x, double y, int fb_w, int fb_h) {
    hover_ = row_at(b, x, y, fb_w, fb_h);
}

void GlFileListUi::on_mouse_button(FileBrowser& b, int button, int action,
                                   double x, double y, int fb_w, int fb_h) {
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;
    const int r = row_at(b, x, y, fb_w, fb_h);
    if (r < 0) return;
    const double now = glfwGetTime();
    if (r == last_click_row_ && now - last_click_time_ < 0.4) {
        last_click_row_ = -1;
        b.activate_request = r;   // двойной клик — запрос «открыть» к сцене
        return;
    }
    b.selected = r;
    last_click_time_ = now;
    last_click_row_ = r;
}

void GlFileListUi::on_scroll(FileBrowser& b, double yoff, int fb_h) {
    b.scroll -= static_cast<int>(yoff) * 3;   // три строки на щелчок колеса
    clamp_scroll(b, fb_h);
}