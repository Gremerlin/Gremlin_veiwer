#include "ssao.hpp"

#include "mesh_pass.hpp"
#include "model.hpp"
#include "render_mode.hpp"
#include "shader_sources.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cstdio>
#include <random>

namespace {

// Создать текстуру-приёмник кадра (без данных).
GLuint make_target_tex(int w, int h, GLint internal, GLenum format, GLenum type,
                       GLint filter) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

// Проверить полноту FBO; при ошибке печатаем статус (программа не падает).
void check_fbo(const char* name) {
    const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE)
        std::fprintf(stderr, "SsaoPass: FBO %s неполон (0x%x)\n", name, st);
}

}  // namespace

void SsaoPass::init() {
    gbuffer_shader_ = Shader(kVertexShader, kGBufferFS);
    ssao_shader_ = Shader(kFullscreenVS, kSsaoFS);
    blur_shader_ = Shader(kFullscreenVS, kBlurFS);
    composite_shader_ = Shader(kFullscreenVS, kCompositeFS);
    glGenVertexArrays(1, &quad_vao_);

    // Фиксированный seed: одинаковый kernel/шум в каждом запуске (тесты).
    std::mt19937 rng(12345);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);

    // Полусфера выборки: больше сэмплов ближе к центру (квадратичный спад).
    for (int i = 0; i < 64; ++i) {
        glm::vec3 v(dist(rng) * 2.0f - 1.0f, dist(rng) * 2.0f - 1.0f, dist(rng));
        const float t = static_cast<float>(i) / 64.0f;
        kernel_[i] = glm::normalize(v) * (0.1f + 0.9f * t * t);
    }
    ssao_shader_.use();
    glUniform3fv(glGetUniformLocation(ssao_shader_.id, "uKernel[0]"), 64,
                 glm::value_ptr(kernel_[0]));

    // Тайл шума 4x4: случайные касательные векторы поворота полусферы.
    float noise[4 * 4 * 4];
    for (int i = 0; i < 16; ++i) {
        noise[i * 4 + 0] = dist(rng) * 2.0f - 1.0f;
        noise[i * 4 + 1] = dist(rng) * 2.0f - 1.0f;
        noise[i * 4 + 2] = 0.0f;
        noise[i * 4 + 3] = 1.0f;
    }
    glGenTextures(1, &noise_tex_);
    glBindTexture(GL_TEXTURE_2D, noise_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 4, 4, 0, GL_RGBA, GL_FLOAT, noise);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

void SsaoPass::release_targets() {
    const GLuint texs[] = {albedo_tex_, normal_tex_, depth_tex_, ao_tex_, blur_tex_};
    glDeleteTextures(5, texs);
    const GLuint fbos[] = {gbuf_fbo_, ao_fbo_, blur_fbo_};
    glDeleteFramebuffers(3, fbos);
    albedo_tex_ = normal_tex_ = depth_tex_ = ao_tex_ = blur_tex_ = 0;
    gbuf_fbo_ = ao_fbo_ = blur_fbo_ = 0;
    w_ = h_ = 0;
}

void SsaoPass::destroy() {
    release_targets();
    if (noise_tex_) glDeleteTextures(1, &noise_tex_);
    if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
    noise_tex_ = quad_vao_ = 0;
    for (Shader* sh : {&gbuffer_shader_, &ssao_shader_, &blur_shader_, &composite_shader_}) {
        if (sh->id) glDeleteProgram(sh->id);
        sh->id = 0;
    }
}

void SsaoPass::ensure_size(int w, int h) {
    if (w == w_ && h == h_) return;
    release_targets();
    w_ = w;
    h_ = h;

    // G-буфер: альбедо + view-нормали (MRT) + глубина-текстура (SSAO сэмплит её).
    albedo_tex_ = make_target_tex(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
    normal_tex_ = make_target_tex(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST);
    depth_tex_ = make_target_tex(w, h, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT,
                                 GL_UNSIGNED_INT, GL_NEAREST);
    glGenFramebuffers(1, &gbuf_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, gbuf_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, albedo_tex_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, normal_tex_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_tex_, 0);
    const GLenum draw_buffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, draw_buffers);
    check_fbo("gbuffer");

    // Окклюзия и её размытие — одноканальные R8, линейная фильтрация.
    ao_tex_ = make_target_tex(w, h, GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR);
    glGenFramebuffers(1, &ao_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, ao_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ao_tex_, 0);
    check_fbo("ao");

    blur_tex_ = make_target_tex(w, h, GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR);
    glGenFramebuffers(1, &blur_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, blur_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, blur_tex_, 0);
    check_fbo("blur");
}

void SsaoPass::fullscreen_tri() {
    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void SsaoPass::draw(const FrameContext& ctx) {
    // Запоминаем целевой FBO вызывающей стороны (окно ИЛИ тестовый FBO)
    // ДО ensure_size: пересоздание целей оставляет привязанным свой FBO.
    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    ensure_size(ctx.fb_w, ctx.fb_h);
    const Settings& s = ctx.s;

    // --- 1) Геометрия модели в G-буфер (без сетки: AO только по модели) ---
    glBindFramebuffer(GL_FRAMEBUFFER, gbuf_fbo_);
    glViewport(0, 0, ctx.fb_w, ctx.fb_h);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    // Очистка MRT раздельная: альбедо = фон, нормали = 0, глубина = 1.
    const GLfloat bg[] = {s.background.r, s.background.g, s.background.b, 1.0f};
    const GLfloat zero[] = {0.0f, 0.0f, 0.0f, 0.0f};
    glClearBufferfv(GL_COLOR, 0, bg);
    glClearBufferfv(GL_COLOR, 1, zero);
    glClearBufferfi(GL_DEPTH_STENCIL, 0, 1.0f, 0);
    gbuffer_shader_.use();
    gbuffer_shader_.set_mat4("uView", ctx.view);
    gbuffer_shader_.set_mat4("uProj", ctx.proj);
    gbuffer_shader_.set_int("uTex", 0);
    draw_meshes(ctx.model, gbuffer_shader_);

    // Пост-проходы без теста глубины: fullscreen-треугольник на весь кадр.
    glDisable(GL_DEPTH_TEST);

    // --- 2) SSAO ---
    glBindFramebuffer(GL_FRAMEBUFFER, ao_fbo_);
    ssao_shader_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depth_tex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, normal_tex_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, noise_tex_);
    ssao_shader_.set_int("uDepth", 0);
    ssao_shader_.set_int("uNormal", 1);
    ssao_shader_.set_int("uNoise", 2);
    ssao_shader_.set_mat4("uProj", ctx.proj);
    ssao_shader_.set_mat4("uInvProj", glm::inverse(ctx.proj));
    ssao_shader_.set_vec2("uNoiseScale", glm::vec2(ctx.fb_w / 4.0f, ctx.fb_h / 4.0f));
    ssao_shader_.set_float("uRadius", s.ssao_radius);
    ssao_shader_.set_float("uBias", s.ssao_bias);
    ssao_shader_.set_int("uSamples", s.ssao_samples);
    fullscreen_tri();

    // --- 3) Размытие 4x4 ---
    glBindFramebuffer(GL_FRAMEBUFFER, blur_fbo_);
    blur_shader_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ao_tex_);
    blur_shader_.set_int("uAo", 0);
    blur_shader_.set_vec2("uTexel", glm::vec2(1.0f / ctx.fb_w, 1.0f / ctx.fb_h));
    fullscreen_tri();

    // --- 4) Композит в прежний FBO + восстановление глубины сцены ---
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev_fbo));
    glViewport(0, 0, ctx.fb_w, ctx.fb_h);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    composite_shader_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, albedo_tex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blur_tex_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, depth_tex_);
    composite_shader_.set_int("uAlbedo", 0);
    composite_shader_.set_int("uAo", 1);
    composite_shader_.set_int("uDepth", 2);
    composite_shader_.set_float("uIntensity", s.ssao_intensity);
    fullscreen_tri();
    glActiveTexture(GL_TEXTURE0);
}
