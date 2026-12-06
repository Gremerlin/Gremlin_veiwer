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
        │    ├─ Renderer (renderer)    ── фон/свет/меши/GPU-скиннинг
        │    ├─ ViewGizmo (gizmo)      ── куб видов, пикинг
        │    └─ UiPanel (ui_panel)     ── ШОВ панели, создаёт фабрикой
        │         │                     create_panel() по panel.backend
        │         ├─ GlPanel (gl_panel)      ── самописная, шрифт 5x7
        │         └─ ImGuiPanel (imgui_panel) ── Dear ImGui, кириллица
        │
        ├─ UvView (uv_view) ── UV-развёртка: свой Shader + build_uv_lines
        │                      (CPU-детектор проблем), панели/гизмо нет
        │
        └─ FileManagerView (file_manager_view) ── файл-менеджер (клавиша O):
             логика браузера + scan_model_dir (CPU-листинг); загрузка модели
             через колбэк open_file → Application::load_model → возврат в 3D
             └─ IFileListUi (file_list_ui) ── ШОВ списка файлов, фабрика
                  create_file_list_ui() по ТОМУ ЖЕ panel.backend
                  ├─ GlFileListUi (gl_file_list)      ── самописный, шрифт 5x7
                  └─ ImGuiFileListUi (imgui_file_list) ── Dear ImGui, кириллица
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
| `FileManagerView` | const Model&, const Settings&, интерфейс IFileListUi, колбэк open_file | камера, панель, гизмо; конкретный backend списка; грузит файл только через колбэк ядра |
| `GlFileListUi` / `ImGuiFileListUi` | FileBrowser& (состояние от сцены), const Settings& | каталоги/активация (логика сцены); грузят файл только через activate_request |
| `Model` | SceneData, AnimationPlayer, IModelLoader (через фабрику), texture | Assimp напрямую |
| `Renderer` | const Model&, const Settings&, OrbitCamera, Grid, Shader | UI, загрузчик |
| `GlPanel` / `ImGuiPanel` | Settings& и AnimationPlayer* (читают/пишут напрямую) | сцены, рендер, ядро |
| `AssimpLoader` | Assimp, SceneData | GL, ядро, рендер |

## Три шва для расширения

1. **ISceneView** (scene_view.hpp) — новый режим = класс-наследник в своих
   файлах + одна строка регистрации в `Application::init_modules`
   (единственное место, знающее конкретные сцены). Ядро и другие сцены
   не меняются. Клавиша U циклически переключает все зарегистрированные сцены
   (сейчас три: ModelView, UvView, FileManagerView); O — прямой переход
   в файл-менеджер и обратно (глобальная клавиша ядра).
2. **IModelLoader** (model_loader.hpp) — замена библиотеки импорта =
   наследник, выдающий `SceneData` по контракту, + ветка в
   `create_model_loader()`. Рендер/анимации/ядро не меняются.
3. **UiPanel** (ui_panel.hpp) — новая GUI = наследник + ветка в
   `create_panel()` (объявлена в ui_panel.hpp, определена в imgui_panel.cpp).
   Выбор — только ключ `panel.backend` в viewer.ini (`imgui` дефолт, `gl`).
   Панель создаёт и владеет СЦЕНА (ModelView), ядро панель не рисует.
   Тем же ключом следует и список файлов файл-менеджера: шов **IFileListUi**
   (file_list_ui.hpp) + фабрика `create_file_list_ui()` (определена в
   imgui_file_list.cpp); реализации GlFileListUi/ImGuiFileListUi, владеет
   сцена FileManagerView. Правило: весь интерфейс — одной установкой конфига.

Другие точки расширения:
- **Файл-менеджер/каталог моделей**: сцена FileManagerView уже есть (O);
  загрузка — через колбэк к `Application::load_model(path)`. Будущие функции
  организации моделей на диске развивают эту сцену.
- **Новые параметры вида**: поле в `Settings` + ключ в `Config::apply` +
  строка в viewer.ini.

## Поток данных за кадр

```
viewer.ini → Config → Settings ─┐
файл .glb → AssimpLoader → SceneData → Model (GL-ресурсы + uv/indices на CPU)
                                │
Application::frame(): dt → AnimationPlayer → Model::update_pose()
                      → активная сцена.draw(w, h)
                          ModelView: Renderer(model, camera, settings) → гизмо → панель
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
- **FileManagerView — зритель данных + запрос к ядру**: `const Model&`
  (только путь для стартового каталога) + `const Settings&`; загрузку файла
  делает не сам, а через колбэк `open_file` → `Application::load_model`.
- **ModelView — не чистый зритель**: `Model&` + `Settings&`. Пишет состояние
  проигрывания (`player.toggle_play()` по пробелу, `bind_animation` панели)
  и настройки вида (G/W, ползунки). Геометрию модели только читает —
  Renderer принимает `const Model&`.
- **Renderer — чистый рисовальщик**: `const Model&`, `const Settings&`,
  ничего не меняет.