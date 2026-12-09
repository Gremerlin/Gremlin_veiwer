# Карта архитектуры model-viewer

Краткая схема: какие классы есть, где лежат, кто кем владеет и кто на кого
ссылается. Подробный журнал изменений и конвенции — в `PROJECT_NOTES.md`,
планы доработки — в `ROADMAP.md`.

Один модуль = пара `include/<имя>.hpp` (объявления) + `src/<имя>.cpp`
(реализация). Сборка: статическая библиотека `viewer_lib` + тонкий `main.cpp`;
тесты линкуют ту же библиотеку.

## Общая картина: кто кем владеет

```
main.cpp (~10 строк)
 └─ Application (app) ── МЕНЕДЖЕР СЦЕН: окно GLFW, цикл, конфиг,
    │                    загрузка модели, U — смена сцены, Esc — выход
    │
    ├─ Settings (settings)      ── все параметры вида (plain data)
    │    ▲ заполняет Config (config) ← config/viewer.ini
    │
    ├─ Model (model)            ── ОБЩИЕ данные модели (живут в ядре,
    │    │                         сцены хранят на них ссылки)
    │    ├─ AnimationPlayer (animation)   ── клипы, время, позы
    │    ├─ IModelLoader (model_loader)   ── ШОВ импорта + фабрика
    │    │    └─ AssimpLoader (assimp_loader) ── единственное место с Assimp
    │    │         выдаёт SceneData (scene_data) ── нейтральный IR
    │    ├─ texture  ── загрузка текстур через stb
    │    └─ goblin   ── процедурная голова (дефолтная модель)
    │
    └─ scenes_: vector<unique_ptr<ISceneView>>  (scene_view — ШОВ сцен)
        │
        ├─ ModelView (model_view) ── 3D-вид, владеет инструментами:
        │    ├─ OrbitCamera (camera)   ── yaw/pitch/distance, Z-up
        │    ├─ Grid (grid)            ── фиксированная сетка XY
        │    ├─ Renderer (renderer)    ── оркестратор кадра: фон, матрицы,
        │    │    │                       выбор активного режима вида
        │    │    └─ IRenderMode (render_mode) ── ШОВ режимов + реестр + фабрика
        │    │         ├─ LitMode (lit_mode)           ── «Свет»
        │    │         ├─ WireframeMode (wireframe_mode) ── «Каркас»
        │    │         ├─ UnlitMode (unlit_mode)       ── «Без света»
        │    │         └─ UnlitAoMode (unlit_ao_mode)  ── «Без света + AO»
        │    │              техники (режим владеет своими):
        │    │              MeshPass (mesh_pass) ── forward-рендер мешей
        │    │              GridPass (grid_pass) ── сетка
        │    │              SsaoPass (ssao)      ── G-буфер→SSAO→blur→композит
        │    ├─ ViewGizmo (gizmo)      ── куб видов, пикинг
        │    ├─ UiPanel (ui_panel)     ── ШОВ панели, создаёт фабрикой
        │    │    │                     create_panel() по panel.backend
        │    │    ├─ GlPanel (gl_panel)      ── самописная, шрифт 5x7
        │    │    └─ ImGuiPanel (imgui_panel) ── Dear ImGui, кириллица
        │    └─ IDesktopIntegration (desktop_integration) ── ШОВ ассоциаций
        │         файлов: регистрация/отмена per-user, фабрика выбирает ОС
        │         (сейчас Linux); панель вызывает через bind_desktop_integration
        │
        └─ UvView (uv_view) ── UV-развёртка: свой Shader + build_uv_lines
                               (CPU-детектор проблем), панели/гизмо нет
```

Общий фундамент отрисовки: **Shader** (shader) — обёртка GLSL,
**shader_sources** — тексты шейдеров; их используют Renderer, ViewGizmo,
GlPanel, UvView. **font** — растровый шрифт 5x7 для GlPanel и гизмо.

## Кто на кого ссылается (ключевые связи)

| Модуль | Знает о | Не знает о |
|---|---|---|
| `Application` | Model, Settings, интерфейс ISceneView; конкретные сцены — только в `init_modules` | как сцены рисуют, панели, рендер |
| `ModelView` | Model&, Settings& (ссылки на ядро), camera/grid/renderer/gizmo, интерфейс UiPanel | конкретный backend панели (выбирает фабрика) |
| `UvView` | const Model&, const Settings&, Shader | камера, панель, гизмо |
| `Model` | SceneData, AnimationPlayer, IModelLoader (через фабрику), texture | Assimp напрямую |
| `Renderer` | OrbitCamera, Grid, IRenderMode (через реестр/фабрику), FrameContext | как режимы рисуют, UI, загрузчик |
| `IRenderMode`-режимы | FrameContext (const Model&/Grid&/Settings& + матрицы), свои техники | окно, ввод, UI, другие режимы |
| `MeshPass`/`GridPass`/`SsaoPass` | FrameContext, Shader, GL | режимы-владельцы, UI, ядро |
| `GlPanel` / `ImGuiPanel` | Settings& и AnimationPlayer* (читают/пишут напрямую); ImGuiPanel ещё IDesktopIntegration* (bind) | сцены, рендер, ядро |
| `IDesktopIntegration` | файловая система per-user (~/.local/share, ~/.config), update-desktop-database (базу MIME намеренно не пересобирает) | UI, ядро, рендер |
| `AssimpLoader` | Assimp, SceneData | GL, ядро, рендер |

## Пять швов для расширения

1. **ISceneView** (scene_view.hpp) — новый режим = класс-наследник в своих
   файлах + одна строка регистрации в `Application::init_modules`
   (единственное место, знающее конкретные сцены). Ядро и другие сцены
   не меняются. Клавиша U циклически переключает все зарегистрированные сцены.
2. **IModelLoader** (model_loader.hpp) — замена библиотеки импорта =
   наследник, выдающий `SceneData` по контракту, + ветка в
   `create_model_loader()`. Рендер/анимации/ядро не меняются.
3. **UiPanel** (ui_panel.hpp) — новая GUI = наследник + ветка в
   `create_panel()` (объявлена в ui_panel.hpp, определена в imgui_panel.cpp).
   Выбор — только ключ `panel.backend` в viewer.ini (`imgui` дефолт, `gl`).
   Панель создаёт и владеет СЦЕНА (ModelView), ядро панель не рисует.
4. **IRenderMode** (render_mode.hpp) — новый режим вида = наследник в своих
   файлах (владеет своими техниками: MeshPass/GridPass/SsaoPass) + значение
   `ViewMode` + запись в `render_mode_registry()` + ветка в
   `create_render_mode()`. Renderer создаёт все режимы из реестра в init и
   делегирует кадру активному (`Settings::view_mode`); выпадашка ImGuiPanel
   строится из реестра и подхватывает новый режим автоматически.
5. **IDesktopIntegration** (desktop_integration.hpp) — ассоциации файлов
   новой ОС = наследник + ветка в `create_desktop_integration()` (выбор ОС
   только в фабрике). Владеет сцена ModelView, панель вызывает через
   `bind_desktop_integration` (образец bind_animation). UI/ядро не меняются.
   Дизайн Windows-реализации — в комментарии к шву. Чистая утилита
   `executable_path()` используется и ядром (поиск конфига рядом с exe).

Другие точки расширения:
- **Файл-менеджер/каталог моделей**: вызывает `Application::load_model(path)`.
- **Новые параметры вида**: поле в `Settings` + ключ в `Config::apply` +
  строка в viewer.ini.

## Поток данных за кадр

```
viewer.ini → Config → Settings ─┐
файл .glb → AssimpLoader → SceneData → Model (GL-ресурсы + uv/indices на CPU)
                                │
Application::frame(): dt → AnimationPlayer → Model::update_pose()
                      → активная сцена.draw(w, h)
                          ModelView: Renderer → активный IRenderMode
                                     (Lit/Wire/Unlit: сетка+меши;
                                      UnlitAo: SsaoPass → сетка поверх)
                                     → гизмо → панель
                          UvView:    текстура меша + UV-сетка (build_uv_lines)
```

## Правила владения и доступа

- Ядро владеет Model/Settings **по значению** и сценами (unique_ptr).
  Поля `settings_`/`model_` объявлены раньше `scenes_` — при разрушении
  сцены умирают раньше данных, ссылки не повисают.
- Сцена владеет своими инструментами и панелью; на данные ядра хранит ссылки.
- Панель пишет значения ползунков прямо в Settings и AnimationPlayer —
  единый источник правды.
- Загрузка модели сразу вписывает её в окно: `on_model_loaded` у ModelView
  вызывает вписывание как по F (поворот камеры сохраняется); сетка не меняется.
- Состояние вида (камера, зум/пан) сохраняется между переключениями сцен.

### Роли доступа к данным (const-корректность)

- **UvView — чистый зритель**: `const Model&` + `const Settings&`.
  Компилятор запрещает сцене менять документ. Если появится правка развёртки,
  сцена станет редактором: const снимается осознанно, а запись идёт через
  узкие пишущие методы Model (синхронизирующие CPU-копию `Mesh::uv` и
  GPU-буфер), а не прямой доступ к полям.
- **ModelView — не чистый зритель**: `Model&` + `Settings&`. Пишет состояние
  проигрывания (`player.toggle_play()` по пробелу, `bind_animation` панели)
  и настройки вида (G/W, ползунки). Геометрию модели только читает —
  Renderer принимает `const Model&`.
- **Renderer — чистый рисовальщик**: `const Model&`, `const Settings&`,
  ничего не меняет. Режимы получают те же данные через `FrameContext`
  (const-ссылки + матрицы камеры) и тоже только рисуют.