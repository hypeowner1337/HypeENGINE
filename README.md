# HypeENGINE
игрушки под хбох 360 ееее

# PANELKA / Xbox360 engine + Windows authoring tools

**0.7.0: Sun + Ambient, Point At, static lightmap baking с тенями,
preview внутри Editor и inline bake для XEX.** Игра остаётся C/XSDK/Xenos для
Xbox360 Freeboot; Win32/OpenGL/WIC — только PC authoring.
Standalone Texture Tool, XEX debug/RGB555 и прежние geometry tools сохранены.

## Root overlay поверх0.5.0 /0.5.1 /0.6.0

**`PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip`** — небольшой cumulative update.
Закрыть оба PC EXE/title, сохранить прежние binaries/свой source fork,
распаковать **прямо в корень проекта с заменой**, без wrapper folder.
Существующие maps/PTX/SDK/settings не входят и не заменяются. Только **новая
независимая** `examples/lighting_lab.pmap` вне levels/. Старые карты не требуют
нового Save. Для отдельной игровой папки заменить **реально запускаемый XEX**
и полностью перезапустить. [UPDATE-0.7.0-RU.txt](UPDATE-0.7.0-RU.txt).

Для новой папки можно взять лёгкую базу0.5.0 и наложить update. SDK нужен только
для rebuild игры и передаётся отдельно; для готовых EXE/XEX WSL не требуется.
Локальная проблема optional WSL features владельца этим update не исправлялась.

- **START_EDITOR.cmd** → `release/PanelkaEditor.exe`.
- **START_TEXTURE_TOOL.cmd** → `release/PanelkaTexture.exe`.
- **BUILD_XBOX.cmd** → только игра, готовый owner SDK, без SDK rebuild.
- **PACK_FOR_AGENT.cmd** → свежий source/assets snapshot для нового чата, без SDK.

### Новый texture workflow

Input folder/Queue folder или Add files multiselect → preview → Output folder
→ Convert queue. Есть recursive scan, Area/Nearest, Cancel и per-file CSV;
разный existing output никогда не заменяется. Library может быть>32 PTX,
но конкретная карта всё ещё32 custom opaque64² slots.

В editor **Ctrl+I → ready PTX**, либо Asset Browser → папка PTX → Import/Apply:
strict validation + **byte-for-byte copy**, не повторный resize. Undo/SaveAs/F6
сохраняют прежнюю dependency semantics. [TEXTURE_TOOL.md](docs/TEXTURE_TOOL.md).

### Освещение0.7.0

Открыть **`examples/lighting_lab.pmap`**, сначала Save As своей копии.
**Lighting → Add / select Sun** → справа Sun/Ambient RGB и intensity →
**«Направить / Point At…»** → клик карты → **Bake static lighting…**.
Есть progress/Cancel, настоящий отдельный atlas shadow preview, один Undo.
**Ctrl+S** сохраняет pixels/charts прямо в PMAP4, **F6** переносит их с картой.
Изменения geometry/light дают **STALE / REBAKE REQUIRED**; старые тени не
применяются молча. Положение Sun — только ручка глобального направления.
Ambient/AO — не multi-bounce GI. Подробно: **[LIGHTING.md](docs/LIGHTING.md)**.
Gameplay/cart и playtest отложены; F5/F6 не запускают игру.

### XEX debug / PS1 colour

Overlay defaultON, **L3+R3** toggle; **Back остаётся quit**. FPS/frame interval,
CPU logic/build/submit, actual indexed draws/submitted triangles и total world
quads. CPU wall scopes не являются GPU timings; cadence по successful submits,
не physics dt. [Определения метрик](docs/STATUS.md).

Opaque lit world получает fixed RGB555 + ordered4×4 после fog/flashlight.
HUD/menu/raw hands/panorama, alpha FX/glow/observer не менялись. Нет graphics menu,
fog-density work, diagnostic modes или игрового inspector. Affine UV/jitter не
входят в первый эффект. PTX остаётся8-bit RGB, OpenGL preview приблизительный.

## Инструменты 0.5

| Возможность | Управление и границы |
|---|---|
| Настоящий Rotate | **R**, ось XYZ и угол; drag влево/вправо, Shift — без углового snap; Rotate once — точный угол |
| Clip | **Shift+X**, линия в Top/Front/Side → Both/Front/Back → Enter; замкнутые грани с caps, один Undo |
| Vertex / projected edge edit | **Shift+V**, выбрать вершины или середину ребра, Ctrl добавляет; drag в плоскости вида; недопустимая невыпуклость отклоняется |
| Cylinder | Geometry → Cylinder: 3–32 стороны, ось XYZ, реальные размеры/грани/коллизия |
| Bevel | Geometry → Bevel: **все рёбра выбранных world boxes**, радиус и 1–4 сегмента; не arbitrary selected-edge CSG |
| Face Edit / UV | **Shift+A**, клик по одной грани; материал, Scale U/V, Offset px, Rotation, Fit, Align to World справа |
| Asset Browser | Materials → Asset Browser; миниатюры, поиск материалов карты или папки изображений, Import / Apply selected |
| Radius Sculpt | Sculpt → Radius Brush: видимый радиус в метрах, Strength, Raise/lower / Smooth / Flatten; drag вверх/вниз, один Undo |
| Прежний point sculpt | **H** / Point Edit, жёлтая вершина по Y, Shift при нажатии — широкая область; **V** Subdivide 5²→9²→17² сохранён |
| Eye / Lock / VisGroups | Иконки Scene и группы Geometry/Lights/Gameplay/Helpers; влияют **только на редактор**, не на игру |

Повороты/Clip/Vertex/Cylinder/Bevel сохраняют **настоящую замкнутую выпуклую
геометрию**. Render, picking, world collision и player support используют её,
а не старый AABB. Box/ramp автоматически становятся convex при нужной операции;
Undo восстанавливает исходный primitive. Rotate не поддерживает heightfields,
boards и moving train. Vertex Edit сохраняет выпуклость, не создаёт вогнутые модели.

UV используют общий C mapping в preview и игре; при scale 1 один tile = 3 м,
смещение в пикселях 64² текстуры. Повторения режутся по границам tiles, в том
числе при повороте UV. Слишком плотная развёртка может превысить mesh budget — F5.

**Пандус теперь Shift+R**, поскольку R занят Rotate. Сохранены Make Hollow
**Ctrl+H**, комнаты/коридоры, W/E/B, entities, 48 Undo/Redo, atomic Save и `.bak`,
Ctrl+I texture / Ctrl+Shift+I panoramic sky, dependency-aware Save As/F6.
Cutaway **выключен по умолчанию**; C временно скрывает выше Work Y + 3.2 м,
а не удаляет крышу. H/Radius Sculpt — только **Y-heightfield над XZ**, не стены/навесы.
Подробности — [EDITOR.md](docs/EDITOR.md).

## Карты и запуск на Xbox/Xenia

```text
папка игры/
  panelka.xex                 ← 0.7.0 после установки update
  levels/
    start.pmap               ← исходная кампания, без изменений
    workshop.pmap            ← прежний маленький пример, без изменений
    feature_yard.pmap        ← пандусы/Hollow/холм/импорт, без изменений
    tool_yard.pmap           ← convex/UV/Cylinder/Bevel/Clip/Sculpt workshop
    my_map.pmap              ← ваша карта под своим именем
    assets/                  ← относительные зависимости (.ptx)
```

При запуске — chooser. **START** в игре открывает меню и ставит симуляцию на паузу;
вверх/вниз — выбрать, **A** загрузить, **B** продолжить, **Y** обновить каталог.
**X** в меню — к checkpoint / после победы reset. Имя/источник текущей карты
видны в HUD, путь выбранного файла — в меню. До31 внешнего PMAP + подписанный
embedded fallback. **Не надо переименовывать Workshop в start.pmap.**

**PMAP1–4 читаются; Sun/bake пишутся в PMAP4, обычные карты — в3.
Старый XEX0.5/0.6 PMAP4 не читает: для lighting заменить Editor и XEX.**
Замените редактор **и XEX** один раз; после этого поддерживаемые правки карт/ассетов
снова data-only. При замене XEX полностью перезапустить title/эмулятор. Build
добавляет только отсутствующие `release/levels` файлы и не перезаписывает ваши.
F5 — проверка; F6 — установка map+assets, **не** запуск Xenia / play-in-editor.

## Проверки0.7.0 / честные границы

Host11/11, ASan+UBSan11/11; Windows EXEs/Wine12commands,591checks; lighting
GUI40/40, Texture CLI29/29. Staging4/toolset17/exporter7/packager7 PASS.
XEX build/check PASS готовым SDK, без SDK/GCC/FFmpeg rebuild; пять прежних
skipped-rldic warnings остаются.26 protected files и original Dust2 неизменны.
[Полные логи/репро](docs/verification/0.7.0/RESULTS.md).

**Новый XEX на Xbox/Xenia, native Windows10 и аппаратный FPS не проверены.**
Все visual captures — Wine/software, не console captures. Нет dynamic shadows,
multi-bounce GI или PIE. Старые ограничения arbitrary model import/general
concave CSG/Sew/prefabs/wall-overhang sculpt и read-only legacy layer сохранены.

## Разработка

```bash
SHOTS=0 bash tools/host/build.sh
bash tools/build_editor.sh        # готовый MinGW → ОБА Windows EXE
bash tools/build.sh               # готовый XSDK → только title
```

[ARCHITECTURE](docs/ARCHITECTURE.md) · [PMAP/PTX](docs/MAP_FORMAT.md) ·
[EDITOR](docs/EDITOR.md) · [BUILD](docs/BUILD.md) · [AGENTS](AGENTS.md).
Сначала smoke владельца/новая задача, не автоматический rebuild SDK.
