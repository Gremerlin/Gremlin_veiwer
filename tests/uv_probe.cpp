// Диагностический дамп Assimp (без GL): UV, нодовые трансформации,
// embedded-текстуры. Инструмент расследования конвенций импорта.
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <cstdio>

// Реализация stb линкуется из viewer_lib (src/texture.cpp) — здесь только объявления.
#include <stb_image.h>

static void dump_node(const aiNode* n, int depth) {
    std::printf("%*snode '%s' transform:\n", depth * 2, "", n->mName.C_Str());
    const aiMatrix4x4& m = n->mTransformation;
    std::printf("%*s  [% .3f % .3f % .3f % .3f]\n", depth * 2, "", m.a1, m.a2, m.a3, m.a4);
    std::printf("%*s  [% .3f % .3f % .3f % .3f]\n", depth * 2, "", m.b1, m.b2, m.b3, m.b4);
    std::printf("%*s  [% .3f % .3f % .3f % .3f]\n", depth * 2, "", m.c1, m.c2, m.c3, m.c4);
    std::printf("%*s  [% .3f % .3f % .3f % .3f]\n", depth * 2, "", m.d1, m.d2, m.d3, m.d4);
    for (unsigned i = 0; i < n->mNumChildren; ++i) dump_node(n->mChildren[i], depth + 1);
}

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(
        argv[1],
        aiProcess_Triangulate |
        aiProcess_GenSmoothNormals |
        aiProcess_CalcTangentSpace |
        aiProcess_JoinIdenticalVertices |
        aiProcess_ImproveCacheLocality |
        aiProcess_TransformUVCoords);
    if (!scene) {
        std::fprintf(stderr, "Assimp: %s\n", importer.GetErrorString());
        return 1;
    }
    std::printf("meshes=%u textures=%u\n", scene->mNumMeshes, scene->mNumTextures);
    dump_node(scene->mRootNode, 0);
    for (unsigned m = 0; m < scene->mNumMeshes; ++m) {
        const aiMesh* mesh = scene->mMeshes[m];
        for (unsigned i = 0; i < mesh->mNumVertices; ++i) {
            const aiVector3D& p = mesh->mVertices[i];
            std::printf("vertex %u: pos=(%.2f, %.2f, %.2f)", i, p.x, p.y, p.z);
            if (mesh->mTextureCoords[0]) {
                const aiVector3D& t = mesh->mTextureCoords[0][i];
                std::printf(" uv=(%.3f, %.3f)", t.x, t.y);
            }
            std::printf("\n");
        }
        const aiMaterial* mat = scene->mMaterials[mesh->mMaterialIndex];
        aiString str;
        if (mat->GetTexture(aiTextureType_BASE_COLOR, 0, &str) == AI_SUCCESS ||
            mat->GetTexture(aiTextureType_DIFFUSE, 0, &str) == AI_SUCCESS) {
            std::printf("material texture ref: '%s'\n", str.C_Str());
            const aiTexture* tex = scene->GetEmbeddedTexture(str.C_Str());
            if (tex) {
                std::printf("embedded: mWidth=%u mHeight=%u (%s)\n",
                            tex->mWidth, tex->mHeight,
                            tex->mHeight == 0 ? "compressed" : "raw texels");
                if (tex->mHeight == 0) {
                    int w = 0, h = 0, n = 0;
                    stbi_set_flip_vertically_on_load(0);
                    unsigned char* px = stbi_load_from_memory(
                        reinterpret_cast<const unsigned char*>(tex->pcData),
                        static_cast<int>(tex->mWidth), &w, &h, &n, 4);
                    if (px) {
                        for (int y = 0; y < h; ++y) {
                            std::printf("image row %d: rgb=(%d,%d,%d)\n", y,
                                        px[(y * w) * 4], px[(y * w) * 4 + 1], px[(y * w) * 4 + 2]);
                        }
                        stbi_image_free(px);
                    }
                }
            }
        }
    }
    return 0;
}
