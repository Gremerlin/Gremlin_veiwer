#include "assimp_loader.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdlib>   // std::atoi
#include <fstream>
#include <iostream>
#include <unordered_map>

// ---------------------------------------------------------------------------
// Вспомогательные функции конвертации Assimp → SceneData.
// ---------------------------------------------------------------------------

namespace {

// aiMatrix4x4 хранит элементы по строкам (a1..d4), GLM — по столбцам,
// поэтому при переносе строки и столбцы меняются местами.
glm::mat4 to_glm(const aiMatrix4x4& m) {
    return glm::mat4(m.a1, m.b1, m.c1, m.d1,
                     m.a2, m.b2, m.c2, m.d2,
                     m.a3, m.b3, m.c3, m.d3,
                     m.a4, m.b4, m.c4, m.d4);
}

glm::vec3 to_vec3(const aiVector3D& v) { return {v.x, v.y, v.z}; }

// Конвертация осей Y-up → Z-up (как to_blender раньше в model.hpp):
// (x, y, z) → (x, −z, y). Столбцы матрицы — образы базисных векторов.
// Живёт в синтетическом корне над деревом файла, поэтому всё дерево
// (статика и анимации) оказывается в Z-up мире, а вершины остаются локальными.
glm::mat4 axis_yup_to_zup() {
    const glm::vec3 ex{1, 0, 0}, ey{0, 1, 0}, ez{0, 0, 1};
    auto conv = [](const glm::vec3& p) { return glm::vec3(p.x, -p.z, p.y); };
    return glm::mat4(glm::vec4(conv(ex), 0.0f), glm::vec4(conv(ey), 0.0f),
                     glm::vec4(conv(ez), 0.0f), glm::vec4(0, 0, 0, 1));
}

// Прочитать файл целиком в байты (для внешних текстур). false = не открылся.
bool read_file_bytes(const std::string& path, std::vector<unsigned char>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

// ---------------------------------------------------------------------------
// Дерево нодов: рекурсивная копия в плоский вектор + карта «имя → индекс»
// (по именам каналы анимации и кости находят свои ноды).
// ---------------------------------------------------------------------------
int copy_nodes(const aiNode* node, SceneData& out,
               std::unordered_map<std::string, int>& by_name) {
    const int index = static_cast<int>(out.nodes.size());
    SceneNode n;
    n.name = node->mName.C_Str();
    n.transform = to_glm(node->mTransformation);
    for (unsigned i = 0; i < node->mNumMeshes; ++i) {
        n.meshes.push_back(static_cast<int>(node->mMeshes[i]));
    }
    out.nodes.push_back(std::move(n));
    // При дубликатах имён оставляем первое вхождение (emplace не перезаписывает).
    by_name.emplace(out.nodes[index].name, index);
    for (unsigned i = 0; i < node->mNumChildren; ++i) {
        const int child = copy_nodes(node->mChildren[i], out, by_name);
        out.nodes[index].children.push_back(child);
    }
    return index;
}

// ---------------------------------------------------------------------------
// Меши: вершины/нормали/UV остаются в локальном пространстве (bind-поза),
// кости и веса переносятся в Vertex. Индексы костей — в списке костей меша.
// ---------------------------------------------------------------------------
SceneMesh convert_mesh(const aiMesh* mesh,
                       const std::unordered_map<std::string, int>& by_name) {
    SceneMesh out;
    out.material = mesh->mMaterialIndex >= 0 ? static_cast<int>(mesh->mMaterialIndex) : -1;
    out.vertices.resize(mesh->mNumVertices);
    for (unsigned i = 0; i < mesh->mNumVertices; ++i) {
        Vertex& v = out.vertices[i];
        v.position = to_vec3(mesh->mVertices[i]);
        if (mesh->HasNormals()) {
            v.normal = glm::normalize(to_vec3(mesh->mNormals[i]));
        } else {
            v.normal = {0.0f, 0.0f, 1.0f};
        }
        if (mesh->mTextureCoords[0]) {
            v.uv = {mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y};
        }
    }
    for (unsigned i = 0; i < mesh->mNumFaces; ++i) {
        const aiFace& face = mesh->mFaces[i];
        for (unsigned j = 0; j < face.mNumIndices; ++j) {
            out.indices.push_back(face.mIndices[j]);
        }
    }

    // Кости: имя → нод скелета, offset — обратная bind-матрица.
    if (mesh->mNumBones > static_cast<unsigned>(kMaxBones)) {
        std::cerr << "Внимание: костей больше " << kMaxBones
                  << " — лишние не поместятся в палитру шейдера: " << mesh->mName.C_Str()
                  << std::endl;
    }
    out.bones.reserve(mesh->mNumBones);
    for (unsigned b = 0; b < mesh->mNumBones; ++b) {
        const aiBone* bone = mesh->mBones[b];
        SceneBone sb;
        sb.name = bone->mName.C_Str();
        const auto it = by_name.find(sb.name);
        sb.node = (it != by_name.end()) ? it->second : -1;
        sb.offset = to_glm(bone->mOffsetMatrix);
        const int bone_index = static_cast<int>(out.bones.size());
        out.bones.push_back(std::move(sb));

        // Веса вершин: до 4 костей на вершину (aiProcess_LimitBoneWeights
        // уже ограничил их четвёркой; лишнее на всякий случай игнорируем).
        for (unsigned w = 0; w < bone->mNumWeights; ++w) {
            const aiVertexWeight& vw = bone->mWeights[w];
            if (vw.mVertexId >= out.vertices.size()) continue;
            Vertex& v = out.vertices[vw.mVertexId];
            for (int k = 0; k < 4; ++k) {
                if (v.weights[k] == 0.0f) {
                    v.bones[k] = bone_index;
                    v.weights[k] = vw.mWeight;
                    break;
                }
            }
        }
    }
    // Нормализуем веса (сумма = 1), иначе скиннинг «усыхает»/«раздувается».
    if (!out.bones.empty()) {
        for (Vertex& v : out.vertices) {
            const float sum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
            if (sum > 0.0f) v.weights /= sum;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Текстуры: ссылка материала → индекс в SceneData::textures.
// Embedded (GLB, ссылка "*N") и внешние файлы приводятся к байтам.
// ---------------------------------------------------------------------------
int resolve_texture(const aiScene* scene, const std::string& dir, const char* ref,
                    SceneData& out, std::unordered_map<std::string, int>& cache) {
    const std::string key = ref;
    const auto cached = cache.find(key);
    if (cached != cache.end()) return cached->second;

    SceneTexture tex;
    // Ссылка вида "*0" — embedded-текстура GLB под индексом 0.
    const aiTexture* embedded = scene->GetEmbeddedTexture(ref);
    if (!embedded && !key.empty() && key[0] == '*') {
        const unsigned idx = static_cast<unsigned>(std::atoi(key.c_str() + 1));
        if (idx < scene->mNumTextures) embedded = scene->mTextures[idx];
    }
    if (embedded) {
        if (embedded->mHeight == 0) {
            // Сжатая: mWidth = размер байтов, pcData = PNG/JPG-файл.
            const auto* bytes = reinterpret_cast<const unsigned char*>(embedded->pcData);
            tex.bytes.assign(bytes, bytes + embedded->mWidth);
            tex.compressed = true;
        } else {
            // Несжатая: массив aiTexel, строки сверху вниз (контракт IR).
            tex.compressed = false;
            tex.width = static_cast<int>(embedded->mWidth);
            tex.height = static_cast<int>(embedded->mHeight);
            tex.bytes.resize(static_cast<size_t>(tex.width) * tex.height * 4);
            for (unsigned y = 0; y < embedded->mHeight; ++y) {
                for (unsigned x = 0; x < embedded->mWidth; ++x) {
                    const aiTexel& t = embedded->pcData[y * embedded->mWidth + x];
                    const size_t dst = (static_cast<size_t>(y) * tex.width + x) * 4;
                    tex.bytes[dst + 0] = t.r;
                    tex.bytes[dst + 1] = t.g;
                    tex.bytes[dst + 2] = t.b;
                    tex.bytes[dst + 3] = t.a;
                }
            }
        }
    } else {
        // Внешний файл: относительные пути разрешаем от папки модели.
        std::string full = key;
        if (!full.empty() && full[0] != '/') full = dir + "/" + full;
        if (!read_file_bytes(full, tex.bytes)) {
            std::cerr << "Не удалось прочитать текстуру: " << full << std::endl;
            return -1;
        }
        tex.compressed = true;  // байты файла декодирует stb на стороне ядра
    }

    const int index = static_cast<int>(out.textures.size());
    out.textures.push_back(std::move(tex));
    cache.emplace(key, index);
    std::cout << "Текстура: " << key << std::endl;
    return index;
}

// ---------------------------------------------------------------------------
// Материалы: базовый цвет + первая текстура base color/diffuse.
// Логика albedo в точности как в прежнем Model::process_mesh.
// ---------------------------------------------------------------------------
void convert_materials(const aiScene* scene, const std::string& dir, SceneData& out) {
    std::unordered_map<std::string, int> tex_cache;
    out.materials.reserve(scene->mNumMaterials);
    for (unsigned i = 0; i < scene->mNumMaterials; ++i) {
        const aiMaterial* mat = scene->mMaterials[i];
        SceneMaterial sm;

        // Одна текстура на меш: сначала base color (glTF PBR), затем diffuse.
        const aiTextureType types[] = {aiTextureType_BASE_COLOR, aiTextureType_DIFFUSE};
        for (aiTextureType type : types) {
            if (mat->GetTextureCount(type) == 0) continue;
            aiString str;
            if (mat->GetTexture(type, 0, &str) != AI_SUCCESS) continue;
            if (str.length == 0) continue;
            const int tex = resolve_texture(scene, dir, str.C_Str(), out, tex_cache);
            if (tex >= 0) {
                sm.texture = tex;
                break;
            }
        }

        // Если текстура есть, albedo по умолчанию белый (не тонируем картинку).
        sm.albedo = sm.texture >= 0 ? glm::vec3(1.0f) : glm::vec3(0.82f, 0.82f, 0.85f);
        aiColor4D base(1.f, 1.f, 1.f, 1.f);
        if (mat->Get(AI_MATKEY_BASE_COLOR, base) == AI_SUCCESS) {
            sm.albedo = {base.r, base.g, base.b};
        } else {
            aiColor3D color(1.f, 1.f, 1.f);
            if (mat->Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS) {
                sm.albedo = {color.r, color.g, color.b};
            }
        }
        // Чёрный albedo вместе с текстурой сделал бы меш невидимым.
        if (sm.texture >= 0 && sm.albedo.r + sm.albedo.g + sm.albedo.b < 0.001f) {
            sm.albedo = glm::vec3(1.0f);
        }
        out.materials.push_back(std::move(sm));
    }
}

// ---------------------------------------------------------------------------
// Анимации: aiNodeAnim → каналы с ключами в СЕКУНДАХ.
// Тики: если mTicksPerSecond задан (FBX часто 30), делим на него;
// иначе считаем, что время уже в секундах (glTF).
// Morph-анимации (aiMeshMorphAnim) пока не поддерживаются — см. PROJECT_NOTES.
// ---------------------------------------------------------------------------
void convert_animations(const aiScene* scene, SceneData& out,
                        const std::unordered_map<std::string, int>& by_name) {
    for (unsigned a = 0; a < scene->mNumAnimations; ++a) {
        const aiAnimation* anim = scene->mAnimations[a];
        SceneAnimation clip;
        clip.name = anim->mName.C_Str();
        const double tps = anim->mTicksPerSecond > 0.0 ? anim->mTicksPerSecond : 1.0;
        clip.duration = anim->mDuration / tps;

        for (unsigned c = 0; c < anim->mNumChannels; ++c) {
            const aiNodeAnim* ch = anim->mChannels[c];
            const auto it = by_name.find(ch->mNodeName.C_Str());
            if (it == by_name.end()) continue;  // нод не найден — канал пропускаем
            SceneChannel channel;
            channel.node = it->second;
            for (unsigned k = 0; k < ch->mNumPositionKeys; ++k) {
                channel.pos_times.push_back(ch->mPositionKeys[k].mTime / tps);
                channel.positions.push_back(to_vec3(ch->mPositionKeys[k].mValue));
            }
            for (unsigned k = 0; k < ch->mNumRotationKeys; ++k) {
                const aiQuaternion& q = ch->mRotationKeys[k].mValue;
                channel.rot_times.push_back(ch->mRotationKeys[k].mTime / tps);
                channel.rotations.emplace_back(q.w, q.x, q.y, q.z);
            }
            for (unsigned k = 0; k < ch->mNumScalingKeys; ++k) {
                channel.scale_times.push_back(ch->mScalingKeys[k].mTime / tps);
                channel.scales.push_back(to_vec3(ch->mScalingKeys[k].mValue));
            }
            if (!channel.pos_times.empty() || !channel.rot_times.empty() ||
                !channel.scale_times.empty()) {
                clip.channels.push_back(std::move(channel));
            }
        }
        out.animations.push_back(std::move(clip));
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// AssimpLoader::load — чтение файла и полная конвертация в SceneData.
// ---------------------------------------------------------------------------
bool AssimpLoader::load(const std::string& path, SceneData& out, std::string& error) {
    Assimp::Importer importer;
    // Постобработка: триангуляция, сглаженные нормали, тангенсы, оптимизация
    // кэша, приведение UV, лимит 4 кости на вершину (для GPU-скиннинга).
    // ВАЖНО: JoinIdenticalVertices убран (склейка вершин ломает веса костей),
    // PreTransformVertices/OptimizeGraph добавлять нельзя — они уничтожают
    // дерево нодов и скиннинг.
    const aiScene* scene = importer.ReadFile(
        path,
        aiProcess_Triangulate |
        aiProcess_GenSmoothNormals |
        aiProcess_CalcTangentSpace |
        aiProcess_ImproveCacheLocality |
        aiProcess_TransformUVCoords |
        aiProcess_LimitBoneWeights);

    if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) {
        error = std::string("Assimp: ") + importer.GetErrorString();
        return false;
    }

    out = SceneData{};
    std::unordered_map<std::string, int> by_name;
    out.root = copy_nodes(scene->mRootNode, out, by_name);
    // Конвертация осей Y-up → Z-up (контракт IR, п.1) — в СИНТЕТИЧЕСКОМ
    // корне над деревом файла. Нельзя класть её в трансформацию корневого
    // нода файла: канал анимации этого нода перезаписал бы её целиком.
    SceneNode axis;
    axis.name = "__axis_yup_to_zup__";
    axis.transform = axis_yup_to_zup();
    axis.children.push_back(out.root);
    out.nodes.push_back(std::move(axis));
    out.root = static_cast<int>(out.nodes.size()) - 1;

    // Папка модели — для разрешения относительных ссылок на текстуры.
    const auto slash = path.find_last_of("/\\");
    const std::string dir = (slash == std::string::npos) ? "." : path.substr(0, slash);

    out.meshes.reserve(scene->mNumMeshes);
    for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
        out.meshes.push_back(convert_mesh(scene->mMeshes[i], by_name));
    }
    convert_materials(scene, dir, out);
    convert_animations(scene, out, by_name);

    if (out.meshes.empty()) {
        error = "Модель не содержит треугольников: " + path;
        return false;
    }
    return true;
}

// Фабрика из model_loader.hpp: пока единственная реализация — Assimp.
std::unique_ptr<IModelLoader> create_model_loader() {
    return std::make_unique<AssimpLoader>();
}
