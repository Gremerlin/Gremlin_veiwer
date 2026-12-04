#include "animation.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------
// Обход дерева: глобальная матрица = глобальная родителя × локальная.
// ---------------------------------------------------------------------------
static void walk(const std::vector<SceneNode>& nodes, int index,
                 const std::vector<glm::mat4>& locals, const glm::mat4& parent,
                 std::vector<glm::mat4>& out) {
    const glm::mat4 world = parent * locals[index];
    out[index] = world;
    for (int child : nodes[index].children) {
        walk(nodes, child, locals, world, out);
    }
}

void compute_node_globals(const std::vector<SceneNode>& nodes, int root,
                          const std::vector<glm::mat4>& locals,
                          std::vector<glm::mat4>& out) {
    if (nodes.empty()) return;
    out.assign(nodes.size(), glm::mat4(1.0f));
    walk(nodes, root, locals, glm::mat4(1.0f), out);
}

// ---------------------------------------------------------------------------
// Сэмплирование ключей: найти пару ключей вокруг времени t и интерполировать.
// Крайние случаи: до первого ключа — первый, после последнего — последний.
// ---------------------------------------------------------------------------
namespace {

// Индекс первого ключа СТРОГО позже t (бинарный поиск по временам).
size_t key_after(const std::vector<double>& times, double t) {
    return static_cast<size_t>(std::upper_bound(times.begin(), times.end(), t) - times.begin());
}

// Доля пути между ключами i0 и i1 (0..1); защита от нулевого интервала.
float key_blend(const std::vector<double>& times, size_t i0, size_t i1, double t) {
    const double span = times[i1] - times[i0];
    return span > 0.0 ? static_cast<float>((t - times[i0]) / span) : 0.0f;
}

glm::vec3 sample_vec3(const std::vector<double>& times, const std::vector<glm::vec3>& values,
                      double t) {
    if (t <= times.front()) return values.front();
    if (t >= times.back()) return values.back();
    const size_t i1 = key_after(times, t);
    const size_t i0 = i1 - 1;
    return glm::mix(values[i0], values[i1], key_blend(times, i0, i1, t));
}

glm::quat sample_quat(const std::vector<double>& times, const std::vector<glm::quat>& values,
                      double t) {
    if (t <= times.front()) return values.front();
    if (t >= times.back()) return values.back();
    const size_t i1 = key_after(times, t);
    const size_t i0 = i1 - 1;
    // slerp — сферическая интерполяция: кратчайшая дуга между поворотами
    // (lerp кватернионов дал бы рывки и неравномерную скорость).
    return glm::slerp(values[i0], values[i1], key_blend(times, i0, i1, t));
}

// Разложить матрицу на позицию/поворот/масштаб (для компонентов без ключей).
// Отрицательный масштаб (зеркалирование) не поддерживается — ограничение.
void decompose(const glm::mat4& m, glm::vec3& t, glm::quat& r, glm::vec3& s) {
    t = glm::vec3(m[3]);
    s = glm::vec3(glm::length(glm::vec3(m[0])),
                  glm::length(glm::vec3(m[1])),
                  glm::length(glm::vec3(m[2])));
    glm::mat3 rot;
    for (int i = 0; i < 3; ++i) {
        rot[i] = glm::vec3(m[i]) / (s[i] > 1e-8f ? s[i] : 1.0f);
    }
    r = glm::quat_cast(rot);
}

}  // namespace

// ---------------------------------------------------------------------------
// AnimationPlayer
// ---------------------------------------------------------------------------

const SceneAnimation* AnimationPlayer::clip() const {
    if (!has_clips() || current < 0 || current >= static_cast<int>(clips->size())) {
        return nullptr;
    }
    return &(*clips)[current];
}

void AnimationPlayer::set_clips(const std::vector<SceneAnimation>* c) {
    clips = c;
    current = 0;
    time = 0.0;
}

void AnimationPlayer::update(double dt) {
    const SceneAnimation* c = clip();
    if (!c || c->duration <= 0.0) return;
    time += dt * static_cast<double>(speed);
    if (loop) {
        time = std::fmod(time, c->duration);
        if (time < 0.0) time += c->duration;  // отрицательная скорость
    } else if (time >= c->duration) {
        time = c->duration;
        playing = false;  // доиграли до конца — стоп
    } else if (time < 0.0) {
        time = 0.0;
        playing = false;
    }
}

void AnimationPlayer::seek(double t) {
    const SceneAnimation* c = clip();
    const double dur = c ? c->duration : 0.0;
    time = std::clamp(t, 0.0, dur);
}

void AnimationPlayer::next_clip() {
    if (!has_clips()) return;
    current = (current + 1) % static_cast<int>(clips->size());
    time = 0.0;
}

void AnimationPlayer::prev_clip() {
    if (!has_clips()) return;
    const int n = static_cast<int>(clips->size());
    current = (current - 1 + n) % n;
    time = 0.0;
}

void AnimationPlayer::evaluate(const std::vector<SceneNode>& nodes, int root,
                               std::vector<glm::mat4>& globals) const {
    if (nodes.empty()) {
        globals.clear();
        return;
    }
    // Локальные матрицы начинаются со статических (bind) трансформаций.
    std::vector<glm::mat4> locals;
    locals.reserve(nodes.size());
    for (const SceneNode& n : nodes) locals.push_back(n.transform);

    const SceneAnimation* c = clip();
    if (c) {
        for (const SceneChannel& ch : c->channels) {
            if (ch.node < 0 || ch.node >= static_cast<int>(nodes.size())) continue;
            // Компоненты без ключей сохраняются из bind-трансформации.
            glm::vec3 t, s;
            glm::quat r;
            decompose(locals[ch.node], t, r, s);
            if (!ch.pos_times.empty()) t = sample_vec3(ch.pos_times, ch.positions, time);
            if (!ch.rot_times.empty()) r = sample_quat(ch.rot_times, ch.rotations, time);
            if (!ch.scale_times.empty()) s = sample_vec3(ch.scale_times, ch.scales, time);
            locals[ch.node] = glm::translate(glm::mat4(1.0f), t) *
                              glm::mat4_cast(r) *
                              glm::scale(glm::mat4(1.0f), s);
        }
    }
    compute_node_globals(nodes, root, locals, globals);
}
