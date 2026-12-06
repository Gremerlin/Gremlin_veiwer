# model-viewer — выжимка для продолжения работы

Просмотрщик 3D-моделей на C++17 / OpenGL 3.3 (GLFW + GLM + Assimp + stb).
Цель — поведение и вид как в Blender: Z-up мир, навигация, гизмо, объектив в мм.
Модели приходят из Blender (glTF/GLB и др.). Есть проигрывание анимаций
(скелетных и нодовых) для FBX/GLB с панелью управления внизу окна.

Дата среза: 2026-12-06 (панель на Dear ImGui, выбор реализации в конфиге).
Всё описанное ниже реализовано, собрано и проверено тестами (12/12 PASS).
Точка отката до рефакторинга архитектуры: коммит 319aa01.

**Планы доработки — в `ROADMAP.md`** (видение: лёгкий инспектор экспорта —
быстрая проверка «текстуры/анимации экспортнулись, ничего не сбилось»;
отчёт о файле, устойчивость FBX, UV-развёртка, debug-режимы и пр.).
Предложения не утверждены к реализации; продолжать работу — с него.

## Сборка и запуск

```bash
./scripts/fetch-cmake.sh                     # если нет системного CMake (портативный в tools/)
./scripts/fetch-imgui.sh                     # Dear ImGui в tools/imgui (один раз, нужен интернет)
./tools/cmake/bin/cmake -S . -B build        # портативный CMake лежит в tools/
./tools/cmake/bin/cmake --build build -j$(nproc)
./tools/cmake/bin/ctest --test-dir build --output-on-failure   # все тесты
./build/model-viewer [путь/к/модели.glb]     # без аргумента — default_model из конфига или гоблин
```

Системные зависимости: `libglfw3-dev`, `libglm-dev`, `libassimp-dev` (5.4.3), `libstb-dev`.
Dear ImGui скачивается скриптом в tools/imgui (в git не попадает, как и CMake);
без него CMake выдаёт ошибку с подсказкой запустить fetch-imgui.sh.
Настройки вида: `config/viewer.ini` (см. README и комментарии в самом файле).

## Структура проекта

Один модуль = пара `include/<имя>.hpp` (объявления) + `src/<имя>.cpp` (реализация).
Весь код прокомментирован по-русски учебным языком. Сборка: статическая библиотека
`viewer_lib` (все модули) + тонкий `main.cpp`; тесты линкуют ту же библиотеку.

```
model-viewer/
├── CMakeLists.txt            # imgui + viewer_lib + model-viewer + 12 тестов (CTest)
├── README.md                 # пользовательская инструкция (сборка, конфиг, управление)
├── PROJECT_NOTES.md          # этот файл
├── config/viewer.ini         # ВСЕ настраиваемые параметры вида (с комментариями)
├── include/                  # объявления модулей (что делает модуль)
│   ├── glad/glad.h, KHR/     # загрузчик OpenGL (сторонний)
│   ├── app.hpp               # Application: окно, цикл, ввод; владеет всеми модулями
│   ├── settings.hpp          # Settings: все параметры + дефолты (plain data)
│   ├── config.hpp            # Config: INI-парсер (key=value, [секции], #комментарии)
│   ├── camera.hpp            # OrbitCamera: yaw/pitch/distance/target, Z-up
│   ├── scene_data.hpp        # IR: нейтральная сцена (ноды/меши/материалы/текстуры/анимации) + Vertex
│   ├── model_loader.hpp      # IModelLoader: интерфейс загрузчика + фабрика (шов замены библиотеки)
│   ├── assimp_loader.hpp     # AssimpLoader: единственное место знания об Assimp
│   ├── model.hpp             # Model/Mesh: SceneData → GL-ресурсы, позы, палитры костей, AABB
│   ├── animation.hpp         # AnimationPlayer: время/клипы/интерполяция ключей/оценка позы
│   ├── texture.hpp           # загрузка текстур (stb): файлы/байты, сырые RGBA с переворотом
│   ├── goblin.hpp            # build_goblin(Model&): процедурная голова
│   ├── grid.hpp              # Grid: фиксированная сетка в XY (z=0)
│   ├── renderer.hpp          # Renderer: фон, сетка, меши, свет, GPU-скиннинг (из Settings)
│   ├── shader.hpp            # Shader: обёртка компиляции/линковки GLSL (+ массив матриц)
│   ├── shader_sources.hpp    # тексты GLSL (меш со скиннингом, линии, solid/textured для UI)
│   ├── gizmo.hpp             # ViewGizmo: куб видов, пикинг, view_angles
│   ├── ui_panel.hpp          # UiPanel: ИНТЕРФЕЙС панели (две реализации, bind_animation)
│   ├── gl_panel.hpp          # GlPanel : UiPanel — самописная панель на OpenGL (верх + низ)
│   ├── imgui_panel.hpp       # ImGuiPanel : UiPanel — панель на Dear ImGui (те же контролы + кириллица)
│   └── font.hpp              # font5x7: растровый шрифт (весь заглавный латинский алфавит) + текстуры текста
├── src/                      # реализации (как делает) + main.cpp (~10 строк) + glad.c
├── scripts/fetch-cmake.sh    # скачивание портативного CMake
├── scripts/fetch-imgui.sh    # скачивание Dear ImGui (v1.91.6) в tools/imgui
├── tools/                    # скачанные cmake/imgui/debs/sysroot (в git не попадают)
├── tests/                    # offscreen-тесты и генераторы тестовых GLB (см. ниже)
└── build/                    # артефакты сборки
```

Ключевые швы для расширения:
- **Библиотека импорта**: новый класс-наследник `IModelLoader` (model_loader.hpp),
  выдающий `SceneData` по контракту; выбор реализации — фабрика
  `create_model_loader()` (сейчас AssimpLoader). Ядро/рендер/анимации не меняются.
- **GUI-библиотека**: шов `UiPanel` использован — реализаций две: `GlPanel`
  (самописная) и `ImGuiPanel` (Dear ImGui). Выбор — ключом `panel.backend`
  в viewer.ini (единственное место выбора: `Application::init_modules`;
  конфиг читается в `run()` ДО создания панели). Новая реализация —
  класс-наследник UiPanel, сцена/рендер не меняются.
- **Файл-менеджер/каталог моделей**: вызывает `Application::load_model(path)`.
- **Новые параметры вида**: поле в `Settings` + ключ в `Config::apply` + строка в viewer.ini.

## Ключевые конвенции (важно не сломать)

- **Мир вьюпорта Z-up** (как Blender): `OrbitCamera::world_up() = (0,0,1)`, сетка в XY.
- **glTF — Y-up.** Конвертация осей `(x, y, z) → (x, −z, y)` выполняется в
  загрузчике: синтетический корневой нод `__axis_yup_to_zup__` НАД деревом файла
  (анимации не могут перезаписать конвертацию). Вершины мешей остаются в
  локальном пространстве (bind-поза) — мировое положение задают матрицы нодов.
- **Контракт SceneData** (scene_data.hpp): Z-up мир, UV v=0 снизу, текстуры —
  байты (сжатые) или сырые RGBA строками сверху вниз, время анимаций в секундах.
- **Assimp 5.4.3 (проверено эмпирически, tests/uv_probe.cpp):**
  - glTF-импортёр переворачивает V координат (`v → 1−v`) к OpenGL-конвенции;
  - поворот осей Blender (−90° вокруг X) лежит в `aiNode::mTransformation` корневого нода;
  - поэтому текстуры грузятся с `stbi_set_flip_vertically_on_load(1)`
    (иначе всё вверх ногами), а нодовые трансформации обязательно накапливаются;
  - флаги постобработки: Triangulate, GenSmoothNormals, CalcTangentSpace,
    ImproveCacheLocality, TransformUVCoords, LimitBoneWeights (4 кости на вершину).
    НЕ добавлять PreTransformVertices/OptimizeGraph (ломают скиннинг);
    JoinIdenticalVertices убран (склейка вершин ломает веса костей).
- **Объектив как в Blender:** сенсор 36 мм, фокусное `focal_mm` (12–200, дефолт 50).
  `fov_y = 2·atan((36/aspect)/(2·f))`. Гизмо использует тот же объектив (аспект 1).
- **Цвета осей Blender:** X красный (0.91,0.26,0.35), Y зелёный (0.38,0.78,0.33),
  Z синий (0.29,0.47,0.86); отрицательные оси ×0.55.

## Что было сделано (журнал изменений)

1. **Текстуры GLB вверх ногами** → `stbi_set_flip_vertically_on_load(1)` в
   `load_texture_file`/`load_texture_memory` + переворот строк в ветке несжатых
   embedded-текстур (`mHeight != 0`). Причина: Assimp нормализует UV к v=0 снизу.
2. **Модель «лежала»** → `process_node` накапливает `mTransformation` по иерархии,
   `process_mesh` применяет к вершинам и нормалям (inverse-transpose) до `to_blender`.
3. **Гизмо-куб видов** (`gizmo.hpp`): полупрозрачный куб, цветные подписи ±X/±Y/±Z,
   подсветка грани, курсор-рука. Клик = плавный снап к виду (~0.3 с, smoothstep,
   кратчайший путь по yaw в `start_view_anim`), drag = свободное вращение вида
   (порог клика 4 px, `gizmo_moved`). Регион: правый верх, 110 px, отступ сверху 48
   (под UI-панелью). Грани: 0:+X 1:−X 2:+Y 3:−Y 4:+Z 5:−Z.
4. **Рассинхрон вращения** → `orbit`: `yaw -= dx` (grab-стиль, сцена следует за
   мышью), `pitch += dy`, clamp ±89°. Вьюпорт и гизмо всегда синхронны (одна матрица).
5. **Заполняющий свет** → в фрагментном шейдере второй направленный diffuse-свет
   `uFillDir = (0.6, 0.5, −0.35)` (против ключевого), `uFillIntensity` 0–2, дефолт 0.35.
   Ключевой свет: `uLightDir = (−0.35, −0.4, −0.8)`, ambient 0.18, spec 0.35/48.
6. **UI-панель** (`ui.hpp`, `font.hpp`): тёмная полоса 36 px сверху, ползунки
   FILL (0–2) и LENS (12–200 мм). Блоки: `bx = 16 + i·340`, шкала `bx+58…bx+250`,
   значение справа. Свой минимальный immediate-mode UI на OpenGL (без библиотек):
   solid/textured шейдеры в shader.hpp, unit-quad, орто-проекция в пикселях.
7. **Гизмо в перспективе** → `lens(focal)`: `fov = 2·atan(18/f)`,
   `dist = max(1.75/tan(fov/2), 2.5)` (защита от камеры внутри куба на широком угле).
   Пикинг — перспективный луч через NDC + slab-тест по кубу [−1,1]³.
8. **Top/Bottom не выравнивались** → `view_angles`: для +Z/−Z теперь фиксированный
   `yaw = −90°` (X вправо на экране; Y вверх для Top, Y вниз для Bottom), pitch ±89°.
   Виды: +X yaw 0, −X yaw 180, +Y yaw 90, −Y yaw −90 (−Y = «спереди» как в Blender).
9. **Скачок вида при загрузке модели** → убран `camera.fit()` из `load_into_app()`;
   загрузка (drag-and-drop) сохраняет положение камеры. Вписывание — только при
   первом запуске и по F/R. Сетка больше не перестраивается под габариты модели:
   фиксированная `grid.build(10, 20)` один раз при старте (перестроение меняло
   масштабную картину сцены и воспринималось как скачок камеры).
10. **Дефолтная модель — голова гоблина** вместо куба (тогда `Model::load_goblin()`,
    после рефакторинга — `build_goblin(Model&)` в goblin.hpp/.cpp): процедурные
    эллипсоиды и трубки по Безье, мир Z-up, лицо в −Y. Череп со скульптурой
    (надбровье, глазницы, скулы, челюсть), длинный острый нос, большие острые уши,
    глаза со щелевидными зрачками, злые брови, ухмылка, клыки. Нормали сглаженные.
11. **Архитектурный рефакторинг (2026-12-04)** — поведение и вид сохранены
    (перенос кода дословно, 7/7 тестов PASS на каждом шаге):
    - header-only модули разделены на пары .hpp/.cpp; `STB_IMAGE_IMPLEMENTATION`
      теперь ровно один — в texture.cpp;
    - `main.cpp` (~330 строк с глобальным `g_app`) → класс `Application`
      (app.hpp/.cpp) + тонкий main.cpp; колбэки GLFW через user pointer;
    - отрисовка сцены вынесена в `Renderer`; свет/фон/сетка/объектив из `Settings`;
      в фрагментный шейдер добавлены uniform'ы uAmbient/uSpecular/uShininess
      (дефолты = прежние константы 0.18/0.35/48);
    - панель за интерфейсом `UiPanel` (ui_panel.hpp), реализация `GlPanel`
      (gl_panel.hpp/.cpp, бывший класс Ui + логика ползунков из main);
      гизмо получил `configure(size, margin, top_margin)`;
    - `Settings` + `Config` (INI без зависимостей) + `config/viewer.ini`:
      стартовая камера (fit_on_start/distance/yaw/pitch/target), свет, фон,
      сетка, default_model (относительный путь от папки конфига), гизмо, панель;
    - тесты встроены в CMake/CTest (таргеты линкуют viewer_lib), добавлен
      config_test; ui_test переведён на GlPanel+Settings (проверки те же);
    - весь код прокомментирован по-русски учебным языком.
12. **Изоляция загрузчика + анимации FBX/GLB (2026-12-04)**:
    - импорт отделён от ядра: `SceneData` (нейтральный IR, scene_data.hpp) +
      `IModelLoader` (model_loader.hpp, отдельный файл с подробными комментариями)
      + `AssimpLoader` (assimp_loader.hpp/.cpp — весь Assimp-код переехал туда);
      `Model` строит GL-ресурсы из SceneData; texture.cpp больше не знает Assimp
      (сырые RGBA грузятся через upload_rgba_flipped);
    - вершины больше НЕ запекаются в мировые координаты: меш хранит индекс нода,
      Renderer задаёт uModel на каждый меш (model.mesh_transform); скинованные
      меши рисуются с единичной uModel и палитрой костей;
    - GPU-скиннинг: Vertex + ivec4 bones/vec4 weights (атрибуты 3/4), в VS
      палитра `uBones[128]` (kMaxBones), матрица кости = global(нод) × offset;
      интерполяция ключей: lerp позиция/масштаб, slerp поворот (animation.cpp);
    - `AnimationPlayer` (animation.hpp/.cpp): клипы, время, play/pause, скорость,
      loop, seek, prev/next; `Model::update_pose()` каждый кадр пересчитывает
      глобальные матрицы нодов и палитры; dt в Application::frame (clamp 0.1 с);
    - нижняя панель анимаций на GlPanel (видна только при наличии клипов):
      PLAY/PAUSE, PREV/NEXT, таймлайн с перемоткой, время/длительность;
      UiPanel получил `bind_animation(AnimationPlayer*)`; пробел — play/pause;
    - шрифт font5x7 дополнен до полного заглавного латинского алфавита + '/';
    - конфиг: секция [animation] (autoplay/speed/loop) + panel.anim_bar_height;
    - новые тесты: loader_test (контракт IR, без GL), animation_test (нодовая
      анимация + тайминг, скиннинг двух костей; ассеты make_test_anim.py),
      ui_test расширен проверками нижней панели. Итого 11/11 PASS.
13. **Панель на Dear ImGui (2026-12-06)** — шов UiPanel использован по назначению:
    - новый модуль `ImGuiPanel` (imgui_panel.hpp/.cpp) — ТОЧНЫЙ перенос контролов
      GlPanel: верхняя полоса FILL/LENS, нижняя полоса анимаций (PLAY/PAUSE,
      PREV/NEXT, таймлайн, время/длительность, имя клипа). Значения — напрямую
      в Settings и AnimationPlayer (тот же контракт);
    - Dear ImGui v1.91.6 скачивается скриптом scripts/fetch-imgui.sh в tools/imgui
      (в git не попадает, как CMake); отдельный статический таргет `imgui`
      (ядро + бэкенды GLFW/OpenGL3), линкуется к viewer_lib. OpenGL3-бэкенд
      использует свой встроенный мини-загрузчик GL — не конфликтует с glad;
    - выбор реализации — ключ `panel.backend` в viewer.ini: `imgui` (дефолт)
      или `gl` (старая панель, не удалена). Конфиг теперь читается в run()
      ДО init_modules; неизвестное значение — предупреждение + imgui;
    - шов UiPanel расширен двумя дефолтными методами: `on_scroll` (панель
      забирает колесо над своими окнами) и `wants_keyboard` (блокировка горячих
      клавиш при вводе текста в GUI). GlPanel не менялся;
    - ввод: бэкенд imgui_impl_glfw ставит свои колбэки GLFW цепочкой к колбэкам
      Application; методы панели сообщают захват (io.WantCaptureMouse/Keyboard).
      Курсором (стрелка/рука) по-прежнему управляет Application
      (ImGuiConfigFlags_NoMouseCursorChange);
    - кириллица: шрифт DejaVuSans.ttf (путь/размер — секция [imgui] конфига),
      диапазон глифов GetGlyphRangesCyrillic; нет файла — встроенный шрифт
      (латиница) + предупреждение. Имена клипов больше не обрезаются;
    - новый тест imgui_panel_test (offscreen): отрисовка полос, кириллица,
      захват ввода, drag ползунка LENS, нижняя полоса с клипами.
      config_test расширен ключами backend/font. Итого 12/12 PASS.

## Управление (текущее)

| Действие | Ввод |
| --- | --- |
| Вращение (grab, как Blender) | ЛКМ вне гизмо/панели |
| Вращение за гизмо | зажать ЛКМ на кубике и тянуть |
| Снап к виду | клик по грани гизмо |
| Панорама | ПКМ или Shift+ЛКМ |
| Зум | колесо |
| Заполняющий свет / объектив | ползунки FILL / LENS сверху |
| Анимации: play/pause | Пробел или кнопка PLAY/PAUSE внизу окна |
| Анимации: перемотка / выбор клипа | таймлайн / PREV-NEXT на нижней панели |
| Сетка / каркас / вписать / сброс / выход | G / W / F / R / Esc |

## Тесты (tests/, все offscreen, скрытое GLFW-окно + FBO)

Генераторы ассетов (python3, без зависимостей):
```bash
python3 tests/make_test_glb.py tests/test_quad.glb        # квад + embedded PNG (верх красный/низ синий)
python3 tests/make_test_pillar.py yup tests/test_pillar_yup.glb
python3 tests/make_test_pillar.py blender tests/test_pillar_blender.glb  # корень повёрнут −90°X
python3 tests/make_test_anim.py node tests/test_anim_node.glb   # куб: translation (0,0,0)→(0,2,0) за 1 с
python3 tests/make_test_anim.py skin tests/test_anim_skin.glb   # квад, 2 кости: правая половина поднимается
```

Сборка и запуск — через CMake/CTest (тесты линкуют viewer_lib, ассеты передаются
автоматически):
```bash
./tools/cmake/bin/cmake --build build -j$(nproc)
./tools/cmake/bin/ctest --test-dir build --output-on-failure
```
- `uv_probe <glb>` — дамп UV, нодовых трансформаций, embedded-текстур Assimp (диагностика).
- `render_test test_quad.glb` — ориентация текстуры: верх экрана красный, низ синий.
- `orientation_test <pillar.glb>` — AABB: колонна стоит вдоль Z (два теста: yup и blender).
- `gizmo_test` — отрисовка гизмо, цветные оси, пикинг, выравнивание Top/Bottom (screen right = +X).
- `ui_test` — панель (GlPanel): ползунки, hit-test, значения LENS (12/106/200);
  нижняя панель анимаций: видимость с клипами, PLAY переключает, таймлайн перематывает.
- `imgui_panel_test` — панель (ImGuiPanel): отрисовка полос, кириллица шрифта,
  захват ввода (WantCaptureMouse), drag ползунка LENS до максимума, нижняя
  полоса анимаций с клипами. Нюансы ImGui в тесте: новое окно с авто-высотой
  первый кадр скрыто (измерение размера) — рисуем два кадра; прямоугольник
  ползунка вычисляется из окна и метрик стиля (LastItemData после End() недоступен).
- `config_test` — INI-парсер: значения, типы, дефолты, отсутствующий файл (без GL);
  выбор панели (panel.backend) и оформление ImGui ([imgui]).
- `loader_test <glb> quad|pillar` — контракт загрузчика (без GL): структура SceneData,
  материал/текстура/UV; Z-up мир после обхода нодов.
- `animation_test <glb> node|skin` — анимации (без GL): нодовая translation + тайминг
  плеера (update/loop/seek); скиннинг: палитра костей двигает правую половину квада.

Все тесты на момент среза: 12/12 PASS.

## Известные ограничения / возможные следующие шаги

- Питч ограничен ±89° (lookAt вырождается на ±90°); Top/Bottom — почти отвес, не математически точный.
- Одна текстура на меш (base color/diffuse); нет normal/roughness/metallic карт, нет PBR.
- Анимации: скелетные (GPU-скиннинг, ≤128 костей на меш — kMaxBones) и нодовые;
  morph-таргеты (shape keys) НЕ поддерживаются; интерполяция только линейная
  (aiAnimBehaviour CONSTANT/LINEAR); блендинга клипов и IK нет; отрицательный
  масштаб (зеркалирование) в decompose не поддерживается.
- UI: две равноправные реализации на выбор (panel.backend в viewer.ini).
  ImGui (дефолт) — кириллица, стандартные виджеты; шрифт/размер — секция [imgui].
  GlPanel (старая) — шрифт 5x7: заглавная латиница/цифры (имена клипов приводятся
  к верхнему регистру и обрезаются до 18 символов), кириллицы нет; ползунки не
  масштабируются под узкие окна (блоки фиксированной ширины ~340 px).
  Высота панелей и диапазоны ползунков настраиваются в viewer.ini.
- Координаты мыши (window) и фреймбуфера считаются 1:1 — на HiDPI может разъезжаться.
- Кэш текстур по строке ссылки (`*0` и т.п.); повторные загрузки модели пересоздают GL-ресурсы.
- Конфиг читается один раз при старте из config/viewer.ini от рабочей папки запуска;
  ползунки не сохраняются обратно в файл.
- Гизмо-текст на очень широком угле (12 мм) мельчает (куб дальше от камеры) — приемлемо.
- Файл-менеджер/каталогизация моделей — запланированное расширение (швы готовы).
