# Архитектура PANELKA 0.7.0

Цель — развивать существующий C/XSDK Xbox360 backend и механику, не подменять
их PC-игрой. Win32/OpenGL/WIC — **только PC authoring**. Пользовательские справочники
сохранены: [Xbox homebrew](xbox360-homebrew-development.md) и
[XSDK incremental build](xsdk-incremental-build.md). Готовый SDK переиспользуется.

## Sun и static lightmaps0.7.0

`lighting.[ch]` — portable offline baker: shared runtime mesh, quad charts с
1-luxel gutters, double-sided triangle BVH, direct Sun/point visibility и local
ambient/AO. Не multi-bounce GI. На PC immutable Level snapshot у worker, atomic
progress/cancel, modal parent, запрет renderer/validation/commands до join.
В XEX `PANELKA_RUNTIME_ONLY` исключает offline baker/BVH, не формат/consumer.

`LevelBake` immutable refcounted object, `level_clone/free` и Undo разделяют
pixels/charts. Подпись authored input и integer emitted topology — **non-security
cache identity**: никаких hash float-bit runtime normals между MinGW/PPC.
Runtime применяет atlas только при совпадении обоих; иначе unshadowed Sun.
PMAP4 встраивает charts + RLE/raw RGB pixels, сохраняет stale identity, не отдельный
asset. Для карт без Sun старый vertex-lighting path сохранён.

`GameVertex` теперь **56B**, прежний48B prefix/normal offset36 сохранён,
`light_uv` offset48 → **TEXCOORD2**. Legacy LevelVertex остаётся48B: prefix-copy,
не memcpy array с новым stride. Shader/CPU mirror: base tint × bilinear atlas×2,
потом прежние flashlight/fog/RGB555. HUD/raw/FX special branches сохранены.
Xbox заранее выделяет16MiB GPU buffer и проверяет64 power-of-two views16…2048,
загрузка после всех reader fences. Нет per-map GPU allocation/leak.

`editor/lighting_ui.inc`: один Sun, arrow/anchor и Point At, Sun+Ambient fields,
modal worker, сохранённый bake в GL1.1 multipass (albedo, equal-depth multiply×2,
alpha-details). Preview не требует multitexture, не эмуляция Xenos/game post-fx.
Статус учитывает actual mesh даже при выключенном preview. F5 сообщает mismatch,
F6 предупреждает перед deploy. Семизначный UI не округляет unchanged binary32
при Apply; normalize направления — только при настоящем изменении.

Workflow/лимиты: [LIGHTING.md](LIGHTING.md). Новый independent example — только
`examples/lighting_lab.pmap`; исходные maps/assets не регенерируются.

## Изменения0.6.0

`tools/texture_tool.c` — отдельный Win32 EXE. UI владеет `TbQueue`, worker только
читает frozen source/target paths и post-ит owned results. Изменение очереди
блокируется до join; Cancel/Close останавливают между файлами, не освобождают
память работающего decoder. `texture_batch.c` enumerates/sorts/keeps relative
subfolders, limits8192 files/depth32, skips child reparse points, формирует
UTF-8/formula-safe CSV. No-clobber temp→rename, identical reuse, no source edits.

`assets_win.c` — WIC decode + deterministic row-streamed Area/Nearest resizer,
max source64MP/16384side. Не полагаться на Fant в Wine: он игнорировался scaler.
PTX import bypass: strict size/length validation, byte copy, copied snapshot
validation. Ctrl+I/Asset Browser path общий. PTX1/PMAP не изменились. Texture Tool
library>32 допустима; map slots32/sky budgets прежние. WIC/COM не входят в XEX.

`main_xsdk.c` считает реальные indexed API calls/slices и indices/3; successful
submitted timestamps, не clamped physics dt. CPU logic/build/submit измеряются
отдельно, submit scope включает SDK blocking, **не GPU time**. Backend передаёт
предыдущий sample через `game_debug_sample`, HUD рисует текст. FPS EMA~0.5s,
FRAME raw; no sample → WAITING. L3+R3 edge independent of menu pause, edge только
первому physics substep. Back quit/START chooser сохранены. World quads — весь
static mesh, counts — отправленное, включая overlay; resolve/present не draw calls.

`panel.frag` RGB555/4×4 ordered pattern читает только `gl_FragCoord.xy`, после
lighting/fog у opaque lit world. CPU mirror в `host_main.c`/`retro.h`; raw HUD,
hands/panorama, observer/FX/glow branches unchanged. Нет new push layout,
нормаль по-прежнему TEXCOORD1. Нет GPU queries, settings menu/affine UV/jitter.
OpenGL authoring preview этот fragment effect не эмулирует.

## Слои

```text
Windows authoring                               Xbox 360
editor/model.c / geometry_tools.c / solid_tools.c  main_xsdk.c
  document/history/tools                         XSDK GPU/controller/audio
editor/view.c                                    ↑ game.h
  projection/picking                             game.c / items.c / fx.c / hud.c
editor/win32_main.c + advanced_ui.inc             world.c / level_runtime.c
  native UI + approximate OpenGL preview          original map.c fallback
editor/assets_win.c (WIC) + asset_browser.c         ↑
             └───────────── shared C ──────────────┘
                level.[ch]    PMAP1/2/3/4 schema/serialization
                geometry.[ch] + poly.[ch] shared solids / queries
                texture_mapping.c face UV / atlas repeat clipping
                assets.[ch]   PTX1, map-relative dependencies/atlas/sky
                catalog.[ch]  bounded .pmap file catalogue
```

`CMakeLists.txt`: при `xsdk_add_xex` строится только Xbox C-цель. Host/model/tests
и Windows targets — в другой ветке. COM/WIC/OpenGL DLL не входят в PowerPC link.
`host_main.c` — software renderer того же GameFrame и gameplay selftests, не новый
runtime backend для пользователя.

## Данные и владение

`Level` владеет arrays brushes/entities/legacy surfaces/**displacements/convex** и
metadata texture/sky. `LevelBrush.kind` (world/boards/train) и `.shape`
(box/четыре ramp/displacement/convex) **независимы**. PMAP1 означает shape=box.
Non-box разрешены только у world brushes, а не у moving train/boards.

`LevelDisplacement` привязан к стабильному **brush_id**, не к индексу массива.
Power 2..4 → 5²/9²/17² samples, физический stride 17, нормализованные высоты.
Grid хранится отдельно: обычные box-карты/history не платят за 289 floats на brush.
`level_clone/free` и editor snapshots учитывают ownership; duplicate копирует grid
с новым ID, delete/shape conversion убирают лишний grid, Undo восстанавливает.

Legacy surfaces immutable в editor. History копирует editable arrays/metadata,
но не большой read-only detail buffer; перенос snapshots сохраняет его отдельно.
Транзакция `ed_begin → изменения → ed_commit/ed_cancel`, 48 Undo/Redo snapshots.
No-op не создаёт новую revision. Sculpt drag всегда от начального snapshot,
а не накопление delta от каждого mouse event.

## Общая геометрия вместо визуальной имитации

`geometry.c` задаёт настоящие грани клина, top-grid, skirts/bottom displacement,
единое направление диагоналей cell и shape-aware ray/body/top/footprint queries.
Эту геометрию используют:
- editor picking, wireframe и textured preview;
- `world.c` mesher, lighting visibility, world_floor/world_blocked;
- player horizontal/body/head collision и высота опоры по всему footprint.

У рампы пять ненулевых граней. У displacement surface — две реальные triangles
на cell, solid volume до min.y, не произвольная полигональная модель/overhang.
Renderer normals могут сглаживаться, collision использует настоящие плоскости.
Box support возвращает сохранённый maxY точно, без lo+(hi-lo) cancellation;
endpoints ramp согласованы с bounds. Floor-contact tolerance1e-5м и ограниченная
пределами попытки шага horizontal AABB correction не дают принять ULP-контакт
за стену и выбросить игрока на удалённый край floor brush.
Прежние radius 0.3, height 1.7, step 0.55 сохранены; слишком крутые склоны не
обещают подъёма. Box-ветка и исходные map builders не переписаны.

`editor/geometry_tools.c`:
- Ramp conversion/creation — обычные undo transactions.
- Hollow — шесть неперекрывающихся осевых slabs, + внутрь / - наружу, проверка
  всей выборки до изменения; не general convex CSG.
- Displacement conversion, регулярное tensor Catmull-Clark/B-spline refinement
  высот (Subdivide), same-resolution smoothing. Boundary locked; нет auto Sew.
- Mouse sculpt в `model.c` меняет world Y, пересчитывает верхние bounds и
  normalized samples. Не даёт опустить поверхность ниже основания.

## Convex / UV / новые editor tools0.5

`LevelConvex` в отдельном owned array по stable brush_id:192vertices,128faces,
64indices/face,512solids/map. Face имеет material и optional LevelUV. Primitive
shape6 bounds — только broad phase; collision использует polygon planes/SAT.
`poly.c` даёт validation, primitive conversion, bounded capped Clip, Cylinder,
all-box-edge Bevel, hull rebuild, body overlap/contact и clipped footprint top.
Single-point footprints явно сохраняют clipped coordinate plane для устойчивого
floor probing; регрессии проверяют real-player descent, не только API geometry.

`geometry.c::geo_visit_full` выдаёт общие surfaces, `geo_pick` — face-aware ray.
`texture_mapping.c` добавляет planar axes, scale/offset/rotation и clipping по
repeat/lighting cell. Repeat coordinates передаются в общий `world_face_tile`,
preview и Xbox не выбирают разные procedural variants. Displaced face axes
фиксированы относительно box face; Fit использует ту же систему координат.
Очень dense mapping отклоняется по bounded work/output budget, не обрезается молча.
В0.5.1 no-explicit-UV PMAP Box использует authored bounds без render-only
snap/grow. Для culling проверяются настоящие углы и закрытый convex occluder;
open/skipped shells и heightfields не доказывают полного перекрытия.
Старая embedded box ветка сохранена:12 baseline→hotfix frames pixel-identical.

`editor/solid_tools.c`: model-level Cylinder/Bevel/Clip/Face transactions; Rotate
и Vertex — preview от snapshot. Rotate предварительно работает в editable clone,
commit preview только при успехе всей выборки; большие legacy details не копирует.
Нулевой угол восстанавливает исходную primitive ownership. Clip/Bevel поздний
failure отменяют всю выборку через ed_cancel. Hull не удаляет interior vertices
тайком: недопустимое перемещение rejected. UV/convex ownership переносится в
clone/duplicate/delete/resize/history/PMAP read-write.

`ed_sculpt_area` — radius in metres, falloff, Raise/Smooth/Flatten выбранных
heightfields; только worldY. Сохранены point API/Shift patch и Subdivide. Stroke
snapshot-relative, один Undo. Height samples перенормализуются при росте bounds.

`advanced_ui.inc` включён только из win32_main.c: contextual Geometry/Sculpt/
Materials ribbons, tool settings, overlays, face Inspector, Scene eye/lock/groups.
Per-object editor_flags независимы от game hidden/solid; session visible_groups
не сериализуются. `asset_browser.c` — native modal ListView thumbnails/search,
map atlas или nonrecursive image folder; path bar с bounded full paths и WIC
thumbnail decode. `assets_win.c` готовит PTX, source images не изменяет. Никакой
этот Win32/WIC код не попадает в Xbox target.

## Assets: Windows декодирует, Xbox только читает

`assets_win.c` использует системный WIC, bounded decode/resize и unique filenames.
На Xbox нет PNG/JPEG codec/COM. PTX1 — фиксированные RGBA bytes, LE u16 размеры;
внутри C API — числовые ARGB words. Явное преобразование, без endian-dependent
struct dump. Материалы 400–431 занимают зарезервированные tiles атласа, не glyphs
или HUD icons. Sky — отдельная 1024×512 texture, не region игрового атласа.

Ссылки relative к **папке карты**, а не CWD. Absolute/device/URL/`..` paths
отвергаются. `assets_prepare` загружает всё в отдельный AssetSet;
`assets_commit` заменяет base/custom atlas и sky только после успешной map build.
`discard` освобождает незавершённую загрузку. См. байтовый контракт в MAP_FORMAT.

Save As/F6 копируют зависимости без замены существующего другого файла;
идентичные разрешены. Undo не удаляет файлы, так как их могут использовать
предыдущие сохранения/другие карты. Не реализован автоматический asset GC.

## Runtime map load / rollback

1. `level_load`: parse + schema/reference/finite/UTF8/budget validation во временный Level.
2. `assets_prepare`: все PTX должны быть готовы до изменения живого мира.
3. `world_build_level`: grid, geometry, bake, ranges и moving-train budget.
4. При успехе — commit assets и move ownership в `level_runtime.c::active`,
   затем reset run. `Box.displacement`/`Box.poly`/`Box.source`/route hints ссылаются на active-owned данные.
5. При mesh-budget failure rebuild последнего good world, восстановление broken
   boards, pickup near/rearming flags и train offset. Player/active identity/
   palette/sky не заменяются. Schema/asset failure не трогают мир вообще.

Это явная остановленная смена карты, не in-frame hot reload и не background
streaming. Открытие файла в editor также preflights зависимости до замены документа;
ошибка Open не оставляет новое имя карты со старыми текстурами.

## Map chooser и GPU lifetime

`catalog.c` использует POSIX dirent/stat или изолированную Win32 enumeration.
До 31 top-level .pmap + именованный embedded fallback; даже при переполнении
выбираются одинаковые первые 31 имени, затем sort. UI не парсит все карты при scan.

`game.c` хранит menu/pending/current source, при menu открытом не шагает физика.
Backend получает ровно один `game_map_request`, завершает `game_map_complete`.
Load failure удерживает предыдущую карту и видимую ошибку. START — menu,
A — load, B — cancel, Y — rescan; X сохраняет прежнюю семантику checkpoint
respawn, а после победы reset run. Current name/source всегда видны в HUD.

Xbox backend перед сменой ждёт **все используемые frame fences**. Только
`status == STATUS_SUCCESS` разрешает reuse (NT_SUCCESS недостаточен для timeout).
Static buffers заранее на 60000 quads и переиспользуются без per-map GPU leak.
После commit повторно загружаются static mesh + atlas + optional sky. Перед
обычным reuse dynamic frame buffers также обязателен успешный fence wait.

`GAME_SKY` — 40×20 sphere radius120, centered on eye, unitless/RAW normal,
opaque/depth-off pass **до** world. Потом восстанавливаются atlas/depth states.
Sampler wrap-U/clamp-V/linear. В0.6.0 fragment shader добавляет world RGB555; normal остаётся TEXCOORD1.
Все крупные GameFrame/world buffers static; не переносить их на ~1MiB Xbox stack.
Процедурный audio feeder и его atomic intent/event interface сохранены.

## Сохранность данных и сборка

Build stages добавляют отсутствующие maps **и assets**, никогда не заменяют
существующие `release/levels` файлы. Linux — `tools/stage_maps.sh`, native Windows
editor build — robocopy с exclude existing. Packaging копирует, не компилирует.
SDK restore/import проверяет закреплённый archive, не генерирует GCC/SDK/FFmpeg.

## Следующие расширения

- Для новых форм — сначала общая geometry + collision + формат/version + tests,
  не только новый OpenGL draw callback.
- Для entities — enum/schema/apply/editor/game/HUD + сохранение старых карт.
- General concave CSG, arbitrary models, seams/Sew/crease, prefabs/custom layers,
  streaming — отдельные этапы. Не обещать полного Hammer на этом фундаменте.
- Collision/mesh spatial grid пока исходного размера/положения; за пределами
  границы clamped, корректность запросов сохраняется, эффективность больших
  новых миров не гарантирована. Бюджеты не означают фиксированный FPS.

Факты проверок и hardware gaps — STATUS; команды — BUILD; следующий агент —
AGENTS/NEXT_SESSION. Host/Wine и XEX sanity не подменяют console acceptance.
