#pragma once

#include "model_loader.hpp"

// ---------------------------------------------------------------------------
// AssimpLoader — реализация IModelLoader на библиотеке Assimp.
//
// Единственное место ядра проекта, где знают про Assimp. Читает форматы
// OBJ/glTF/GLB/FBX/STL/PLY/COLLADA и переводит aiScene в нейтральный
// SceneData (контракт — в scene_data.hpp).
//
// Специфичные для Assimp тонкости, проверенные тестами (tests/uv_probe.cpp,
// render_test, orientation_test), живут здесь:
//  - glTF-импортёр нормализует UV к OpenGL (v=0 снизу) — оставляем как есть;
//  - поворот осей Blender (−90°X) лежит в корне дерева нодов; конвертация
//    Y-up → Z-up (to_blender) живёт в синтетическом корне НАД деревом файла,
//    поэтому всё дерево (включая анимации) оказывается в Z-up мире;
//  - вершины мешей остаются в локальном пространстве (bind-поза) —
//    трансформации нодов НЕ запекаются, это нужно для анимаций;
//  - время анимаций переводится из тиков в секунды (mTicksPerSecond).
// ---------------------------------------------------------------------------
class AssimpLoader : public IModelLoader {
public:
    bool load(const std::string& path, SceneData& out, std::string& error) override;
    const char* name() const override { return "assimp"; }
};
