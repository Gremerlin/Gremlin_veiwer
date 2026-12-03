#include "goblin.hpp"
#include "model.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// ---------------------------------------------------------------------------
// Внутренние помощники процедурной геометрии (anonymous namespace — видны
// только в этом файле). Все формы строятся из треугольников с последующим
// вычислением сглаженных нормалей.
// ---------------------------------------------------------------------------
namespace {

constexpr float kPi = 3.14159265358979f;

// Плавная ступенька: 0 при x<=a, 1 при x>=b, между — smoothstep-интерполяция.
// Используется как «маска влияния» деформаций: чтобы бугор/впадина сходили
// на нет плавно, без швов на поверхности.
float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Сглаженные нормали: нормаль вершины = сумма нормалей прилегающих граней
// (векторное произведение рёбер даёт нормаль, пропорциональную площади).
// Без этого поверхность выглядела бы гранёной.
void smooth_normals(std::vector<Vertex>& v, const std::vector<unsigned>& idx) {
    for (auto& vert : v) vert.normal = glm::vec3(0.0f);
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3& p0 = v[idx[i]].position;
        const glm::vec3& p1 = v[idx[i + 1]].position;
        const glm::vec3& p2 = v[idx[i + 2]].position;
        const glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
        v[idx[i]].normal += n;
        v[idx[i + 1]].normal += n;
        v[idx[i + 2]].normal += n;
    }
    for (auto& vert : v) {
        const float len = glm::length(vert.normal);
        vert.normal = len > 1e-8f ? vert.normal / len : glm::vec3(0.0f, 0.0f, 1.0f);
    }
}

// Квадратичная кривая Безье: p0 — начало, p2 — конец, p1 — «магнит»,
// задающий изгиб. n отрезков аппроксимации.
std::vector<glm::vec3> bezier(const glm::vec3& p0, const glm::vec3& p1,
                              const glm::vec3& p2, int n) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / n, s = 1.0f - t;
        pts.push_back(s * s * p0 + 2.0f * s * t * p1 + t * t * p2);
    }
    return pts;
}

// Кубическая кривая Безье: два «магнита» — для S-образных изгибов (рот).
std::vector<glm::vec3> bezier3(const glm::vec3& p0, const glm::vec3& p1,
                               const glm::vec3& p2, const glm::vec3& p3, int n) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / n, s = 1.0f - t;
        pts.push_back(s * s * s * p0 + 3.0f * s * s * t * p1 + 3.0f * s * t * t * p2 + t * t * t * p3);
    }
    return pts;
}

// Эллипсоид (UV-сфера): stacks колец по широте, slices долек по долготе.
// deform — функция «скульптуры»: получает точку базового эллипсоида и
// возвращает деформированную (так череп превращается в голову с челюстью,
// надбровьем и глазницами). identity = без деформации.
template <class Deform>
void ellipsoid(std::vector<Vertex>& v, std::vector<unsigned>& idx,
               const glm::vec3& center, const glm::vec3& radii,
               int stacks, int slices, Deform deform) {
    const unsigned base = static_cast<unsigned>(v.size());
    for (int iy = 0; iy <= stacks; ++iy) {
        const float phi = kPi * static_cast<float>(iy) / stacks;  // от полюса к полюсу
        for (int ix = 0; ix <= slices; ++ix) {
            const float th = 2.0f * kPi * static_cast<float>(ix) / slices;
            const glm::vec3 d(std::sin(phi) * std::cos(th), std::sin(phi) * std::sin(th), std::cos(phi));
            v.push_back({center + deform(d * radii), {0.0f, 0.0f, 1.0f},
                         {static_cast<float>(ix) / slices, static_cast<float>(iy) / stacks}});
        }
    }
    // Два треугольника на каждую ячейку сетки; порядок обхода — против
    // часовой стрелки снаружи (требование GL_CULL_FACE).
    for (int iy = 0; iy < stacks; ++iy) {
        for (int ix = 0; ix < slices; ++ix) {
            const unsigned a = base + iy * (slices + 1) + ix;
            const unsigned b = a + 1, c = a + slices + 2, d2 = a + slices + 1;
            idx.insert(idx.end(), {a, d2, c, a, c, b});
        }
    }
}

// Трубка/конус вдоль пути: в каждой точке пути — эллиптическое кольцо
// (rmaj — большой радиус, rmin — малый). hint задаёт направление большой
// оси (например, уши плоские спереди-назад). Радиус ~0 на конце = остриё.
// Торцы закрываются веером треугольников.
void tube(std::vector<Vertex>& v, std::vector<unsigned>& idx,
          const std::vector<glm::vec3>& path,
          const std::vector<float>& rmaj, const std::vector<float>& rmin,
          const glm::vec3& hint, int radial) {
    const int n = static_cast<int>(path.size());
    const unsigned base = static_cast<unsigned>(v.size());
    // Локальный базис каждого кольца: T — касательная к пути,
    // S — большая ось (hint, очищенный от компоненты вдоль T), B — малая.
    std::vector<glm::vec3> S(n), B(n);
    for (int j = 0; j < n; ++j) {
        const glm::vec3 t = glm::normalize(path[std::min(j + 1, n - 1)] - path[std::max(j - 1, 0)]);
        glm::vec3 s = hint - t * glm::dot(hint, t);
        s = glm::length(s) > 1e-6f ? glm::normalize(s) : glm::vec3(1.0f, 0.0f, 0.0f);
        S[j] = s;
        B[j] = glm::cross(t, s);
    }
    for (int j = 0; j < n; ++j) {
        for (int k = 0; k < radial; ++k) {
            const float a = 2.0f * kPi * static_cast<float>(k) / radial;
            v.push_back({path[j] + S[j] * (rmaj[j] * std::cos(a)) + B[j] * (rmin[j] * std::sin(a)),
                         {0.0f, 0.0f, 1.0f},
                         {static_cast<float>(k) / radial, static_cast<float>(j) / (n - 1)}});
        }
    }
    for (int j = 0; j + 1 < n; ++j) {
        for (int k = 0; k < radial; ++k) {
            const unsigned a = base + j * radial + k;
            const unsigned b = base + j * radial + (k + 1) % radial;
            const unsigned c = base + (j + 1) * radial + (k + 1) % radial;
            const unsigned d2 = base + (j + 1) * radial + k;
            idx.insert(idx.end(), {a, b, c, a, c, d2});
        }
    }
    // Крышки: веер от центральной точки к кольцу (порядок обхода разный,
    // чтобы нормали крышек смотрели наружу — назад и вперёд по пути).
    const unsigned c0 = static_cast<unsigned>(v.size());
    v.push_back({path.front(), {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
    v.push_back({path.back(), {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}});
    for (int k = 0; k < radial; ++k) {
        const unsigned a = base + k, b = base + (k + 1) % radial;
        idx.insert(idx.end(), {c0, b, a});
        const unsigned a2 = base + (n - 1) * radial + k, b2 = base + (n - 1) * radial + (k + 1) % radial;
        idx.insert(idx.end(), {c0 + 1, a2, b2});
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Сборка головы. Каждый элемент — отдельный Mesh со своим цветом:
// череп, нос, уши, глаза, зрачки, брови, рот, клыки. Числа ниже — пропорции
// «на глаз», подобранные вручную; мир Z-up, лицо смотрит в −Y.
// ---------------------------------------------------------------------------
void build_goblin(Model& model) {
    model.clear();
    model.path = "(goblin)";
    model.aabb_min = glm::vec3(std::numeric_limits<float>::max());
    model.aabb_max = glm::vec3(std::numeric_limits<float>::lowest());

    const glm::vec3 skin(0.45f, 0.60f, 0.32f);
    const glm::vec3 eye_color(0.93f, 0.89f, 0.60f);
    const glm::vec3 pupil_color(0.04f, 0.04f, 0.05f);
    const glm::vec3 brow_color(0.12f, 0.16f, 0.09f);
    const glm::vec3 mouth_color(0.10f, 0.08f, 0.08f);
    const glm::vec3 fang_color(0.92f, 0.90f, 0.82f);
    const auto identity = [](const glm::vec3& p) { return p; };

    // Завершение элемента: сглаженные нормали → расширение AABB → GL-буферы.
    auto finish = [&](std::vector<Vertex>& v, std::vector<unsigned>& idx, const glm::vec3& color) {
        smooth_normals(v, idx);
        for (const auto& vert : v) {
            model.aabb_min = glm::min(model.aabb_min, vert.position);
            model.aabb_max = glm::max(model.aabb_max, vert.position);
        }
        model.meshes.push_back(Model::upload(v, idx, 0, color));
    };

    // Череп: эллипсоид со скульптурой — надбровье, глазницы, скулы, челюсть.
    {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        ellipsoid(v, idx, {0.0f, 0.0f, 0.0f}, {0.95f, 1.0f, 1.02f}, 48, 64,
            [](const glm::vec3& p0) {
                const auto sq = [](float x) { return x * x; };
                const glm::vec3 d = glm::normalize(p0);  // направление на сфере
                glm::vec3 p = p0;
                if (p.y < 0.0f) p.y *= 0.88f;            // лицо чуть площе
                const float t = std::clamp(-d.z, 0.0f, 1.0f);
                const float jaw = 1.0f - 0.42f * std::pow(t, 1.5f);  // челюсть сужается вниз
                p.x *= jaw;
                p.y *= jaw;
                p.y -= 0.10f * t * t;                    // подбородок чуть вперёд
                const float front = std::max(0.0f, -d.y);
                // Надбровный валик: гауссов бугор поперёк лба (−Y).
                p.y -= 0.17f * std::exp(-sq((d.z - 0.30f) / 0.16f))
                             * std::exp(-sq(d.x / 0.60f)) * front;
                for (float sx : {-1.0f, 1.0f}) {
                    // Глазницы: впадины в направлении глаз.
                    const glm::vec3 socket = glm::normalize(glm::vec3(0.45f * sx, -0.85f, 0.22f));
                    p -= d * 0.20f * sstep(0.80f, 0.97f, glm::dot(d, socket));
                    // Скулы: небольшие бугры по бокам.
                    const glm::vec3 cheek = glm::normalize(glm::vec3(0.70f * sx, -0.55f, -0.20f));
                    p += d * 0.07f * sstep(0.86f, 0.99f, glm::dot(d, cheek));
                }
                // Область рта слегка выступает вперёд.
                const glm::vec3 muzzle = glm::normalize(glm::vec3(0.0f, -0.9f, -0.45f));
                p.y -= 0.10f * sstep(0.80f, 0.98f, glm::dot(d, muzzle));
                return p;
            });
        finish(v, idx, skin);
    }

    // Нос: длинный острый конус по дуге, кончик слегка опущен.
    {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        const auto pts = bezier({0.0f, -0.70f, 0.10f}, {0.0f, -1.55f, -0.02f},
                                {0.0f, -2.15f, -0.42f}, 16);
        std::vector<float> rmaj, rmin;
        for (size_t i = 0; i < pts.size(); ++i) {
            const float t = static_cast<float>(i) / (pts.size() - 1);
            const float r = 0.26f * std::pow(1.0f - t, 0.9f) + 0.001f;
            rmaj.push_back(r);
            rmin.push_back(r);
        }
        tube(v, idx, pts, rmaj, rmin, {0.0f, 0.0f, 1.0f}, 20);
        finish(v, idx, skin);
    }

    // Уши: большие острые «лопухи», плоские спереди-назад, торчат вверх-в стороны.
    for (float sx : {-1.0f, 1.0f}) {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        const auto pts = bezier({0.80f * sx, 0.05f, 0.15f}, {1.45f * sx, 0.20f, 0.42f},
                                {2.05f * sx, 0.30f, 0.85f}, 12);
        // Большая ось эллипса перпендикулярна Y → ухо тонкое спереди-назад.
        const glm::vec3 hint = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f),
                                                         pts.back() - pts.front()));
        std::vector<float> rmaj, rmin;
        for (size_t i = 0; i < pts.size(); ++i) {
            const float t = static_cast<float>(i) / (pts.size() - 1);
            rmaj.push_back(0.34f * std::pow(1.0f - t, 0.7f) + 0.001f);
            rmin.push_back(0.11f * std::pow(1.0f - t, 0.9f) + 0.001f);
        }
        tube(v, idx, pts, rmaj, rmin, hint, 16);
        finish(v, idx, skin);
    }

    // Глаза в глазницах + вертикальные щелевидные зрачки.
    for (float sx : {-1.0f, 1.0f}) {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        ellipsoid(v, idx, {0.37f * sx, -0.55f, 0.24f}, {0.22f, 0.22f, 0.22f},
                  20, 28, identity);
        finish(v, idx, eye_color);
        v.clear();
        idx.clear();
        // Зрачок: сплюснутый по X эллипсоид → вертикальная щель.
        ellipsoid(v, idx, {0.37f * sx, -0.76f, 0.25f}, {0.045f, 0.07f, 0.12f},
                  12, 16, identity);
        finish(v, idx, pupil_color);
    }

    // Брови: злые, внутренние концы опущены к переносице.
    for (float sx : {-1.0f, 1.0f}) {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        const auto pts = bezier({0.16f * sx, -0.84f, 0.46f}, {0.42f * sx, -0.68f, 0.56f},
                                {0.66f * sx, -0.44f, 0.62f}, 8);
        std::vector<float> r(pts.size(), 0.05f);
        tube(v, idx, pts, r, r, {0.0f, 0.0f, 1.0f}, 8);
        finish(v, idx, brow_color);
    }

    // Рот: широкая ухмылка, уголки приподняты.
    {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        const auto pts = bezier3({-0.50f, -0.62f, -0.40f}, {-0.22f, -0.86f, -0.52f},
                                 {0.22f, -0.86f, -0.52f}, {0.50f, -0.62f, -0.40f}, 16);
        std::vector<float> r;
        for (size_t i = 0; i < pts.size(); ++i) {
            const float t = static_cast<float>(i) / (pts.size() - 1);
            r.push_back(0.012f + 0.033f * std::sin(kPi * t));  // утолщение в середине
        }
        tube(v, idx, pts, r, r, {0.0f, 0.0f, 1.0f}, 10);
        finish(v, idx, mouth_color);
    }

    // Клыки: два маленьких конуса вниз от верхней губы.
    for (float sx : {-1.0f, 1.0f}) {
        std::vector<Vertex> v;
        std::vector<unsigned> idx;
        const std::vector<glm::vec3> pts = {
            {0.28f * sx, -0.74f, -0.44f}, {0.29f * sx, -0.77f, -0.53f}, {0.29f * sx, -0.78f, -0.62f}
        };
        const std::vector<float> r = {0.045f, 0.025f, 0.001f};
        tube(v, idx, pts, r, r, {0.0f, 1.0f, 0.0f}, 8);
        finish(v, idx, fang_color);
    }
}