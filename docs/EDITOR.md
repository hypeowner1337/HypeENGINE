# Windows World Editor 0.7.0

**Новое0.7.0 — Lighting**: Add / select Sun → Sun RGB/intensity и Ambient
справа → **«Направить / Point At…»** → клик карты → **Bake static lighting…**.
Прогресс/Cancel, реальный atlas preview, inline PMAP4, stale/rebake/Undo.
Открыть отдельный `examples/lighting_lab.pmap`, сначала Save As своей копии.
Подробное руководство: **[LIGHTING.md](LIGHTING.md)**. Не PIE/запуск игры.

Сохранено0.6.0: **ready PTX** в Ctrl+I и Asset Browser — strict validation + побайтная
копия в assets/, **без** WIC reconversion. Для batch подготовки запустить отдельный
**START_TEXTURE_TOOL.cmd**, не искать converter tab в editor.
[Workflow/лимиты](TEXTURE_TOOL.md). Библиотека может быть>32, карта — всё ещё32 slots.
PS1 effect/debug реализованы в XEX; approximate OpenGL view не повторяет RGB555.

Hotfix0.5.1 сохраняет все инструменты/управление0.5.0. Runtime PMAP Box теперь
использует те же authored bounds, что preview/Convex, без отдельного snap/grow.
Карту менять не требуется; для исправления игры установить новый **XEX**, а не
только editor EXE. [Актуальная установка0.7.0](../UPDATE-0.7.0-RU.txt).

Запуск — `START_EDITOR.cmd` или `release/PanelkaEditor.exe`, Windows x64.
Нужен системный OpenGL-драйвер; используются штатные Win32/OpenGL/WIC DLL,
не нужны XSDK, WSL, браузер, .NET, Python или отдельный image runtime.
По умолчанию открывается Workshop. **Ctrl+O → `levels/feature_yard.pmap`**
рядом с EXE — пример функций0.4; **tool_yard.pmap** — новый convex/UV workshop0.5. Сначала сохраните свою копию!

## Основной рабочий цикл

1. Ctrl+N: пол + один player spawn. Ctrl+Shift+S — имя своей карты.
2. Room/Corridor/Floor/Wall или B — создавать реальные блоки. Room — оболочка
   с дверью, Corridor открыт с двух концов. Это обычные editable brushes.
3. W — Move, E — Scale; LMB и XYZ/угловые ручки. Inspector Position — **центр**,
   Size — полный размер. Ctrl+LMB/Scene/рамка в пустом 2D — multiselect.
4. Entity + — light, pickup, checkpoint, waypoint, goal, observer. Spawn уникален:
   не удалять, а перемещать. Его Y — ноги, а не камера.
5. F5 — общая schema/asset/mesh/grid validation. Ctrl+S — сохранить с `.bak`.
6. F6 — установить карту и её ассеты в `levels/` рядом с запускаемым XEX.
   В игре START → имя файла → A. F6 не запускает игру/эмулятор.

## Geometry: Rotate, Clip, Vertex, Cylinder и Bevel

**R Rotate**: выберите solid world brushes (box/ramp/convex) или entities.
Ниже toolbar выберите ось XYZ и Angle / step, затем **Rotate once** для точного
числа градусов; допустимы отрицательные углы. Для preview тащите мышью
влево/вправо; Shift отключает угловой snap. Центр — общий центр bounds выделения.
Изменяются реальные vertices/planes/коллизия. Esc отменяет drag, release — одна
Undo; возвращение к нулю сохраняет primitive без лишней Undo. Не применимо к
heightfield, breakable boards и moving train. У entity поворот вокруг Y меняет yaw.

**Shift+X Clip**: выбрать world brush(es), провести линию в Top/Front/Side.
Стрелка показывает normal; Keep **Both / Front / Back**, затем Enter / Apply Clip.
Каждая полученная часть закрывается настоящим cap. Если плоскость не пересекает
interior **каждого** выбранного brush либо превышены лимиты, вся операция
отклоняется. Esc сбрасывает ещё не применённую плоскость. Это не concave CSG.

**Shift+V Vertex**: выбрать один box/ramp/convex; видны vertices и середины рёбер.
Клик по vertex/ребру, Ctrl+клик добавляет/убирает выбранные vertices; drag двигает
их в плоскости вида со snap. В ортографическом виде совпадающие в проекции
вершины выбираются вместе — удобно двигать целое поперечное ребро. Для одной
передней вершины используйте 3D. Любая допустимая форма остаётся **выпуклой**;
interior/degenerate/concave edit красным rejected и release отменяет весь drag.
Это не свободный concave mesh modeller.

**Cylinder**: Geometry → Cylinder, world X/Y/Z размеры, 3–32 стороны и ось caps.
Примитив baked в convex, не шесть box faces. Размеры соответствуют реальным bounds
даже для нечётного числа сторон; W/E/R работают дальше.

**Bevel**: Geometry → Bevel, выбранные **World / Box**, radius≥0.025m и segments1–4.
1 — chamfer; 2–4 — полигональный rounded profile. Изменяются **все рёбра** каждого
box, включая corner closures. Radius должен оставлять объём по всем осям.
Один Undo возвращает исходные boxes; arbitrary convex/selected-edge bevel нет.
Все новые solids ограничены512/map,192vertices/128faces/64vertices-per-face.

## Materials: отдельная грань, UV и Asset Browser

1. **Shift+A / Materials → Face**; кликнуть именно поверхность в любом виде.
2. Справа FACE EDIT / UV MAPPING: material и пять чисел влияют **только на неё**.
   Apply face / UV или Enter применяет одной Undo-операцией.
3. **Scale U/V**: при1 один tile=3m; больший scale — крупнее текстура,
   отрицательный отражает. Допустима абсолютная величина0.03125…1024.
4. **Offset U/V** в pixels64² texture (64px=одно повторение), ±100000;
   Rotation в градусах, ±36000. Ноль scale / NaN / Inf запрещены.
5. **Fit** обнуляет rotation и укладывает projected face в один tile.
   **Align to World** возвращает shared world-planar mapping (scale1, offsets0,
   rotation0). Очень маленькая face может не пройти Fit — задайте scale вручную.

Preview и Xbox используют один C mapping. Repeats режутся по границам atlas tile,
поэтому rotated UV не захватывают соседний материал. Это может увеличить mesh;
очень маленький scale на большой стене — повод проверить **F5**, не гарантия FPS.
На displacement top оси X/Z стабильны при скульптинге. UV world-planar, не обещается
автоматический texture lock при последующем перемещении/повороте solid.

**Asset Browser**: Materials → Asset Browser / Browse Materials справа.
- Map materials: встроенные и custom tiles, миниатюры80px, поиск по названию/ID.
- Browse folder либо **Folder: абсолютный путь → Open**: PNG/JPEG/BMP/TIFF/GIF/**PTX**,
  не рекурсивно, максимум256 успешно прочитанных images. Bad files пропускаются,
  счётчик показан; bad folder сохраняет предыдущий список.
- Выбрать thumbnail → Import / Apply selected. В Face Edit меняется только
  текущая face, в обычном режиме — все грани selected brushes + paint material.
- Folder image импортируется в opaque64² PTX и регистрируется среди32 map slots;
  оригинальный image не меняется. **Ready PTX копируется без конвертации**. Save/F6 переносит PTX dependency, не PNG.

## Radius Brush и editor-only организация

Sculpt → **Radius Brush** — отдельный режим, не замена H Point Edit.
Сначала Create Grid из выбранного world box/ramp или выбрать существующий patch.
При наведении видны круг/центр, вершины внутри radius. **Radius(m)**0.125…64,
кнопки +/- или Ctrl+Wheel; **Strength**>0…16. Drag вверх/вниз:
- Raise/lower — вертикальный signed delta с falloff;
- Smooth — смешивает локальную высоту с соседями;
- Flatten — приближает высоты к **Y первого попадания** данного stroke.

Stroke работает по выбранным heightfields, может захватить несколько patches;
целый drag — одна Undo. Внешние vertices внутри radius тоже могут двигаться.
Это **только world Y над XZ**, не wall sculpt/overhangs. H возвращает прежний
single-point/Shift-wide режим; V Subdivide и Smooth All не удалены.

**Scene**: первый значок Eye скрывает объект только для authoring preview/picking,
второй Lock запрещает selection/edit, но оставляет видимым. Undo возвращает flags;
они сохраняются с объектом в PMAP3. **Game invisible / Collision** в Inspector —
другие, игровые свойства, не путать.

**VisGroups** Geometry/Lights/Gameplay/Helpers фильтруют editor view/list/picking;
выключенная группа не пропадает из файла и не выключает игровые lights/triggers.
Группы фиксированные, их включение — состояние сессии, не custom layers format.

**Cutaway C**, изначально OFF: только perspective preview срез выше **Work Y+3.2m**.
Порог подписан в viewport, плоскость видна; PgUp/PgDn меняют Work Y на шаг grid.
Это не удаление roof/геометрии и не runtime hidden. Сначала выключите Cutaway,
если видите незнакомый срез. Скрытые editor-объекты не возвращаются от этого toggle.

## Настоящие пандусы

- **Shift+R** или Create → Ramp создаёт клин, изначально подъём к -Z.
- Inspector → World / Ramp uphill **+X, -X, +Z, -Z**, затем Apply.
  Альтернатива — Create → Convert selected shape.
- Min/max определяют ширину, длину и перепад высоты. W/E и Inspector работают
  как у блока. Материалы и tint сохраняются, инструменты undoable.
- Подъём непрерывный, не лестница. Боковые/высокая стенки и низ также участвуют
  в коллизии; над низкой частью нет невидимой AABB-крышки.
- Только world brushes. Moving train / breakable boards пока остаются box.
  Очень крутой склон не является обещанием подъёма пешком: шаг 0.55 м,
  ограничение нормали для подъёма сохранено. Для обычного пандуса делайте длину
  заметно больше высоты.

## Make Hollow

1. Выделить один или несколько **World / Box** brushes.
2. **Ctrl+H** / Edit → Make Hollow.
3. Толщина в метрах: **+0.25** — внутрь с прежним внешним размером;
   **-0.25** — наружу с прежним внутренним размером.
4. Получаются шесть независимых текстурированных стен, без перекрывающегося
   твёрдого центра. Исходный блок заменяется. **Один Ctrl+Z** возвращает его.

Толщина минимум 0.025 м; внутри должно оставаться место. Ошибка/лимит brushes
не оставляет половину оболочки. Это обычная осевая оболочка, не произвольный CSG:
рампы/displacement не Hollow. Дверь сама не вырезается: удалите одну стену и
соберите две боковины + перемычку, либо используйте готовый Room с дверью.
Стены можно менять/удалять/копировать по отдельности.

## Displacement, скульптинг и Subdivide

1. Выделить world box или ramp с нужными X/Z-границами и положением основания.
   Create → **Displacement from selected top (5 x 5)**.
2. **H** — прежний Point Edit. **F** приблизит выделение во всех видах.
3. LMB на жёлтой вершине и вертикальный drag — её высота по Y.
   **Shift в момент нажатия** затрагивает соседние вершины. Работает в 3D и 2D.
   W/E возвращают обычные Move/Scale. Изменение высоты — одна drag/Undo-операция.
4. **V / Create → Subdivide + round displacement**:
   **5×5 → 9×9 → 17×17**. Растёт сетка и действительно скругляется профиль.
5. Create → **Smooth displacement (same resolution)** сглаживает без роста
   сетки; доступно и на 17×17. Ctrl+Z/Y восстанавливают точные samples.

Это regular Catmull-Clark/B-spline refinement высот, не только smooth normals.
Внешняя граница при Subdivide/Smooth сохраняется, но автоматического Sew между
независимо отредактированными соседними patches пока нет. Границы соседей нужно
согласовать вручную. Поверхность — heightfield над XZ: объём от min.y до верха
твёрдый, нет пещер/навесов и произвольного XYZ vertex edit. Sculpt не опускает
вершины ниже основания; при подъёме расширяет верхние bounds. Поворота patch нет.

В Inspector **Light grid (1–4)** — прежняя детализация lighting, **не** power
displacement. Для настоящего сглаживания используйте V/Smooth. Конвертация назад
в box/ramp убирает grid, но Undo восстанавливает его. Duplicate делает независимую
копию grid; Delete удаляет grid вместе с owning brush.

## Импорт своих текстур

- Сначала сохраните карту, чтобы у неё была папка зависимостей.
- **Ctrl+I** / Level → Import world texture. PNG, JPEG, BMP, TIFF, GIF или готовый PTX64²;
  для анимированных файлов берётся первый кадр.
- Windows WIC декодирует image, PC Area-resizer готовит **64×64**, затем записывает
  **PTX1** с непрозрачными RGB. Ready PTX проверяется и копируется побайтно.
  Прозрачность/материалы с alpha здесь не поддержаны.
- Появляется `Imported / имя` в списке материалов. Если выделены brushes, новый
  материал применяется ко всем граням. В **Face Edit** — только к выбранной грани.
  Без выделения — регистрация и paint material для новых brushes.
- До **32 imported материалов** (ID 400–431) на карту; исходный атлас не заменяется.
  Вход ограничен 16384×16384 и 64 мегапикселями до resize.

Создаются уникальные `assets/tex….ptx`; PNG на Xbox не нужен. Не переименовывайте
зависимость отдельно от PMAP. Undo отменяет metadata/назначение, **но не удаляет
файл** с диска: предыдущие save/другие карты могут на него ссылаться. Автоматического
garbage collection/удаления unused material slots пока нет. Исходные картинки
держите отдельно; sample PNG лежат в `levels/assets/`.

## Небо

**Ctrl+Shift+I** / Level → Import panoramic sky. Вход — **equirectangular
панорама 2:1**, не cube-cross и не шесть отдельных faces. Файл конвертируется
в непрозрачный **1024×512 PTX1**, `assets/sky….ptx`. Ready PTX1024×512
принимается здесь без re-encoding, но не как world texture.

- Level → Sky yaw — градусы в UI, радианы в PMAP.
- Level → Remove custom sky — прежнее процедурное туманное небо; Undo возвращает.
- В игре отдельный unlit/depth-off sky pass, не нарисованная дальняя стена.
  Редактор показывает ту же панораму/ориентацию. Освещение мира при этом
  автоматически не меняется: добавляйте light entities отдельно.

## Save As, F5 и F6: что именно делают

**Ctrl+S / Ctrl+Shift+S:** проверяют PMAP, наличие/размеры PTX и реальные engine
budgets. PMAP записывается через временный файл + атомарную замену, предыдущая
версия — `.bak`. Существующие карты не мигрируются сами при открытии, только при Save.

**Save As** в другую папку копирует все зависимости по относительным путям.
Одинаковый существующий файл можно использовать; **другой файл с тем же именем
никогда не затирается** — операция сообщает конфликт. Исходная карта/ассеты не
перемещаются. После неудачи могут остаться уже скопированные новые зависимости,
но существующие данные не заменяются. Не храните единственную копию проекта.

**F5** — validation общим C-кодом, не play-in-editor. Не доказывает достижимость
всех мест карты, приемлемый FPS или корректное размещение вашего spawn.

**F6** сначала сохраняет авторский файл, затем предлагает имя `.pmap` в `levels/`
рядом с EXE. Выберите папку **рядом с тем XEX, который реально запускаете**.
Копирует map + PTX, target map заменяется атомарно с `.bak`; имя/путь открытого
авторского документа остаются прежними. Ничего не переименовывается в start
скрытно. Сетевой передачи/автозапуска эмулятора нет.

PMAP3 поддерживается с XEX0.5.0; **PMAP4 с Sun/bake требует XEX0.7.0**.
Hotfix0.5.1 сохранён. Существующие карты пересохранять не нужно.
Поддерживаемые правки карты дальше — только данные, без rebuild:
START → выбрать имя → A. Y обновляет список. При замене самого XEX эмулятор/title
нужно полностью закрыть и открыть, а не сделать только внутриигровой restart.

## Остальное управление

| Клавиши/мышь | Действие |
|---|---|
| RMB + WASD / Q,E | Perspective fly / вниз, вверх; Shift быстрее |
| MMB / Wheel | панорама / zoom вокруг курсора в 2D |
| F / Home | рамка выделения / всей карты |
| Tab / двойной клик вида | один viewport / четыре |
| W / E / B | Move / Scale / нарисовать блок в Top, Front или Side |
| R / Shift+R | Rotate / Ramp |
| Shift+X / Shift+V / Shift+A | Clip / Vertex / Face UV |
| Ctrl+H / H / V | Hollow / Point Sculpt / Subdivide |
| G / [ и ] | snap / шаг сетки 0.0625…16 м |
| PgUp / PgDn | Work Y, шаг сетки |
| C | PC cutaway выше Work Y + 3.2 м |
| Ctrl+D / Delete | дубликат / удалить; spawn защищён |
| Ctrl+Z / Ctrl+Y | Undo / Redo, 48 операций |
| Esc | отменить drag; иначе снять выделение |
| Ctrl+S / Ctrl+Shift+S | Save / Save As |
| Ctrl+O / Ctrl+N | Open / New |
| Ctrl+I / Ctrl+Shift+I | текстура / панорамное небо |
| F5 / F6 | validation / установка map + assets |

Inspector: Ctrl+A выделяет текст; Enter/Apply применяет одной undo-операцией;
десятичный разделитель — точка. Brush: tint, collision/invisible, light grid,
skip-face mask, kind/shape. Keep per-face сохраняет шесть разных материалов.
Spawn/checkpoint yaw — градусы UI; pickup 1 лом, 2 огнетушитель, 3 тележка;
goal 1 обычный finish, 2 поезд +X с соответствующей box-геометрией.
Waypoint leg ссылается на checkpoint index (spawn=0); ссылки model корректирует
при копировании/удалении checkpoint. Наблюдатели сохранены, охота выключена.

## Честные ограничения

Нет общего concave CSG, произвольного model import, Sew/crease, prefab/custom layers или PIE.
Rotate/Clip/Vertex — world boxes/ramps/convex; не train/boards/heightfields.
Bevel — все рёбра box, не arbitrary selected-edge bevel.
PMAP1-детали read-only: сохраняются losslessly, но не связаны автоматически
с перенесённой стеной. PC lighting/фильтрация приблизительны, не эмуляция Xenos.
PMAP1/2/3/4 читаются; writer4 для Sun/bake/lighting settings, иначе3.
Обновите **и редактор, и XEX0.7 один раз**: XEX0.5/0.6 PMAP4 не читают. Потом поддерживаемые изменения снова data-only.
Реальные Windows10/Xbox проверки владельцем — checklist в STATUS.md.
