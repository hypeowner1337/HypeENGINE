# Передача разработки — PANELKA 0.7.0

АКТУАЛЬНО0.7.0 — LIGHTING ONLY
Sun/arrow + Sun RGB/intensity + Ambient RGB/intensity, Point At click, Bake
progress/Cancel/Undo, реальный baked preview в editor, inline PMAP4 + XEX.
Это direct Sun/point visibility + local ambient/AO, НЕ multi-bounce GI.
GameVertex56B/lightUV48/TEXCOORD2, old normal36/TEXCOORD1. Runtime-only XEX
не включает offline baker. Actual input+topology freshness; stale/mismatch
не использует старые тени. Worker locks global mesher/render до join.
Новый отдельный examples/lighting_lab.pmap — сначала Save As. Не регенерировать
levels/Dust2/assets. Gameplay/cart/playtest отложены. F5/F6 не PIE.

Root overlay0.7.0 поверх0.5.x/0.6.x, UPDATE-0.7.0-RU.txt и .sha256. Matching
бинарники/QA: docs/STATUS.md и verification/0.7.0. Host/sanitizers11/11,
WindowsWine591/12commands, lighting GUI40, CLI29.26protected unchanged.
Native Windows/Xbox/Xenia/FPS не проверены,5rldic warnings. SDK готовый:
НЕ rebuild GCC/SDK/FFmpeg, WSL отложен, для готовых файлов не нужен.

ДАЛЕЕ — СОХРАНЁННОЕ ОСНОВАНИЕ0.6.0; ЕГО PINS/QA ИСТОРИЧЕСКИЕ


## Актуально0.6.0

Standalone `PanelkaTexture.exe`/`START_TEXTURE_TOOL.cmd`: batch input/output,
multiselect/drop/recursive, preview, deterministic WIC+Area/Nearest, worker8192,
Cancel/Close boundary, unique UTF-8 CSV. Editor Ctrl+I/Asset Browser принимает
ready world64²/sky1024×512 PTX по типу, strict validation + byte copy, не WIC
reconversion. Library>32 не меняет32 map material slots. См. TEXTURE_TOOL.md.

XEX debug defaultON, **L3+R3** edge, **Back quit** сохранён; successful submit
cadence не physics clamp, FPS EMA, last frame/CPU scopes/actual indexed call
counts/submitted triangles/full world quads. Нет GPU-time/scan-out claim.
Fixed RGB555+ordered4×4 у lit opaque world, raw HUD/hands/panorama/observer/FX/glow
branches preserved. Нет settings menu/fog tuning/affine UV/jitter/diagnostic views
или игрового inspector; не удалять старый property Inspector редактора.

Matching binaries/QA: STATUS и verification/0.6.0. Host/sanitizer10/10,
Wine520portable, CLI29, converter GUI22, editor PTX GUI16. Native Windows10/
Xbox360/new XEX in Xenia/FPS не проверены. Historical GUI78 не новый run.
Hotfix0.5.1 включён, Dust2/assets/maps/готовый SDK сохранены. Current delivery —
root overlay0.5.x, `UPDATE-0.6.0-RU.txt`/`.sha256`. Старые hotfix manifests не
соответствуют изменённому0.6.0 дереву и служат историческим snapshot.

WSL владельца отложен (0x800f080c на оба optional features в облегчённой19045).
Причина likely stripped components, не доказана; ничего не исправлено.
Владелец разрешил разработку/сборку здесь и проверит XEX сам. Не делать local
WSL prerequisite для использования готовых файлов, не запускать SDK rebuild.

## Исторический hotfix0.5.1 — включён в0.6.0

Маленький root overlay поверх0.5.0, только изменённые code/docs/tests и EXE/XEX.
Установка — HOTFIX-0.5.1-RU.txt в корне. Нет maps/assets/SDK/settings/shaders.
Authored Box без snap/grow; cull только полностью закрытой панели по реальным
углам, не open/skipped/heightfield occluder. Embedded render path сохранён.
Box top=maxY bit-exact, floor tolerance1e-5 и bounded horizontal AABB correction.
Repro: feet0.799999952 против maxY0.800000012 давал18.313м сдвиг, не trigger/
respawn. Теперь exact tunnel entry30/60/120Hz PASS,0deaths;32 новых checks.
Dust2 НЕ регенерировался: SHA e735d17005948c69f03b9735f4abf2500c19dff3404343bf57eceebcdd79f07a.
Старая T-tunnels-B.route ОБХОДИЛА upper tunnels — не приписывать ей это покрытие.
Доказательства именно исторического hotfix — docs/verification/0.5.1/RESULTS.md;
исторические0.5.0 логи не выдавать за этот run.

## Актуальный проект

Владелец сохраняет работу и запускает **PACK_FOR_AGENT.cmd** в своём текущем
каталоге. ZIP из exports/ + текст NEXT_SESSION_RU.txt передаются следующему агенту.
Нужны исходники/карты/assets, не только EXE/XEX. Всё вне проекта прикладывается
отдельно. Последующие локальные несобранные правки могут опередить binaries —
сверять SHA/версию и реальный код, не полагаться на старую историю чата.

Export v1.1: штатный PowerShell/.NET Windows10, **System.IO.Compression и
System.IO.Compression.FileSystem** загружаются до ZIP API. Не удалять первую:
исправляет прежний реальный PS5.1 ZipArchiveMode failure. Повторный nativePS5.1
запуск не подтверждён здесь; pwsh7/Linux regression PASS. Existing archive и
чужой .partial не удаляются. SDK/caches/logs/archives/.env/private-key types/
links исключаются; это source transfer, не полный backup. Секреты внутри обычных
исходников exporter не распознаёт, пользователь проверяет состав перед отправкой.

## Уже завершено

Прочитать AGENTS/STATUS/ARCHITECTURE/MAP_FORMAT. Не добавлять с нуля:
- 0.4 ramps/Hollow/heightfield5²–17²/Subdivide/Smooth/import/sky/SaveAs/F6/chooser;
- 0.5 PMAP1–3 read/write3, convex mesh/rays/SAT/top/contact, Rotate/Clip/Vertex;
- Cylinder3–32XYZ, all-box-edge Bevel1–4segments;
- Face material/UV/Fit/World и shared atlas-repeat clipping;
- searchable thumbnail/folder WIC Asset Browser;
- Y-only Radius Brush Raise/Smooth/Flatten с Undo и прежним H-point/Shift-wide/V;
- Scene Eye/Lock/фиксированные VisGroups, editor-only;
- Tool Yard15brushes/8entities/7convex/1grid/1923quads, reused Yard PTX.

**R Rotate / Shift+R Ramp / Shift+X Clip / Shift+V Vertex / Shift+A Face.**
Cutaway defaultOFF; C срезает preview выше WorkY+3.2m, не удаляет roof.
Original start/workshop/feature_yard/assets и shaders в0.5 не менялись.

## Исторический проверенный результат0.5.1

- Host9/9 CTests; hotfix32, solid119, feature133, format78, runtime28, gameplay28+28,
  две demo runtime checks. Sanitizers+unsigned-char9/9.
- Windows/Wine446portable checks; GUI50+28recorded checks (с repeated save checks),
  реальный mouse/controls/WIC/Save-reload, не только model API.
- 12 embedded-original frames baseline→hotfix полностью pixel-equal.
- Exact Dust2 entry30/60/120Hz PASS;6984 supported trajectories без непредусмотренных
  horizontal jumps; обычные off-edge respawns отдельно, не заявление0deaths всего sweep.
- Toolset17/exporter7/staging4 PASS. Ready owner GCC15.3/XSDK unchanged.
- Editor1095559bytes / XEX815104bytes; hashes в STATUS, логи и harness в
  verification/0.5.1. Исторический0.4/0.5.0 evidence не переименован.

**Не подтверждено:** actual Xbox360, этот XEX в Xenia, native Windows10/PS5.1/WSL
first-run и native robocopy. Пять прежних xenia_scan rldic warnings — не linker
error и не доказанная причина поведения карт. Не пересобирать SDK из-за них.
Отдельные старые GUI F6 conflict/missing-source negatives остаются непроверенными;
portable staging/rollback suites свежие. Честно разделять это с GUI0.4 positives.

## Важные границы и регрессии

Convex≤512/map,192vertices/128faces/64vertices-per-face. Rotate/Clip/Vertex только
solid world primitives/convex (не heightfield/train/boards); Bevel все рёбра box.
Concave room строится несколькими convex pieces. Нет arbitrary concave CSG/model
pipeline/Sew/crease/prefab/custom layers/PIE. Radius Sculpt меняет только Y,
сам по себе не заменяет wall/overhang edit. Boundary Subdivide/Smooth locked;
Radius может затронуть boundary. Нет auto Sew соседних patches.

Rotate preview staged/atomic, including later-object failure; zero-angle restores
primitive without Undo. Clipped point-footprint coordinate фиксируется точно на
плоскости, иначе был15-tick airborne glitch downhill; regression1681probes + actual
player test теперь PASS с0airborne. Displaced-face UV axes и procedural tile
selection preview/runtime общие. Не удалять эти guards как «лишние».

Editor flags не game flags, session VisGroups не PMAP layer format. Legacy details
read-only, history не копирует их большой buffer; active runtime pointers owned by
Level. Mesh/UV budgets не гарантируют FPS; сложный SAT дороже AABB.

## Продолжение

1. Получить факты smoke владельца по STATUS: Tool Yard, смена карт, collision,
   GPU/sky, performance, его Windows. При сбое нужен panelka.log + карта/assets.
2. Затем конкретная новая задача, не очередная смена backend/SDK.
3. Возможные отдельные этапы: Sew/crease, persistent custom groups/prefabs,
   model/asset pipeline, general CSG — только с согласованным scope и общими
   format/model/preview/runtime/collision tests.

Использовать тот же owner SDK archive из toolchain/, не пересобирать GCC/FFmpeg.
Build staging — missing-only, не перезаписывать authored maps/assets. После
изменений обновлять версии/docs/tests/binaries. Normal TEXCOORD1 и GPU fence
STATUS_SUCCESS guards сохранить. Пользовательские Xbox/XSDK guides сохранены.
