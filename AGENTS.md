# Handoff — PANELKA 0.7.0

Начать с `docs/STATUS.md`, затем `ARCHITECTURE/MAP_FORMAT/EDITOR/BUILD` по задаче.
Реальные файлы + свежий PACK_FOR_AGENT export — источник состояния, не память чата.
`NEXT_SESSION_RU.txt` — запрос следующему агенту; `docs/NEXT_SESSION.md` — передача.

## Текущий результат0.7.0 — lighting only

`src/lighting.[ch]`: offline direct Sun/point shadows, ambient/local AO, не GI;
quad atlas2048²/16MiB, shared runtime triangles/BVH. PMAP1–4 read, writer4 при
Sun/bake/custom lighting, иначе3;64MiB file cap. Immutable refcounted LevelBake
в clone/free/Undo. Current = authored input identity + actual integer topology;
missing/stale/mismatched → unshadowed Sun, без Sun прежний vertex path.
Signatures non-security; runtime float-bit hashing не возвращать (MinGW/PPC ULP).

`editor/lighting_ui.inc`: Sun/arrow/Point At, Sun+Ambient fields, modal immutable
worker/cancel/join, GL1.1 multipass preview. Пока worker жив, renderer **и** timer/
commands/validation/input не могут обращаться к shared mesher. WM_PAINT тоже
guarded. Unchanged seven-digit fields не должны округляться при Apply.
`GameVertex`56B/lightUV offset48/TEXCOORD2; legacy48B prefix копировать по vertex,
не массивом с новым stride. Normal36/TEXCOORD1 и FragCoord.xy сохранены.
Xbox16MiB buffer/64preflighted views, fence-safe upload; baker excluded from XEX.

Root overlay0.7.0 поверх0.5.x/0.6.x: `UPDATE-0.7.0-RU.txt`/`.sha256`.
Единственный новый пример **examples/lighting_lab.pmap**, не levels/ и не Dust2.
Сначала его Save As. Docs: LIGHTING/STATUS и verification/0.7.0. Готовые файлы
не требуют WSL. Matching pins в STATUS/новом overlay verifier, не старых0.6pins.
Host/sanitizer11/11, WindowsWine12commands/591checks, lighting GUI40, CLI29,
staging4/toolset17/exporter7/packager7.26protected unchanged + Dust2SHAonly.
Native Windows/Xbox/Xenia/FPS не проверены,5rldic warnings остаются.

**Только lighting. Gameplay/cart и playtest отложены.** Не добавлять новые
entities/diagnostic modes/игровой inspector/graphics menu/fog tuning заодно.
Сохранять готовые authored карты, не регенерировать/подменять геометрию.

## Сохранённое основание0.6.0 (исторические pins/QA ниже)

Root overlay поверх0.5.0/0.5.1, cumulative с hotfix0.5.1. Инструкция —
`UPDATE-0.6.0-RU.txt`, текущий manifest — `UPDATE-0.6.0.sha256`.

- **Standalone `PanelkaTexture.exe`**, запуск `START_TEXTURE_TOOL.cmd`.
  Batch input/output, multiselect/drop/folder/recursive, preview, Area/Nearest,
  worker queue8192, Cancel/close-after-current-file, уникальный UTF-8 CSV.
  `tools/texture_tool.c`, `texture_batch.[ch]`, `editor/assets_win.[ch]`.
  WIC decode + собственный row-streamed resizer: не возвращать зависимость от
  Fant scaler — Wine мог silently использовать nearest для обоих modes.
- Output opaque64² PTX1, **8-bit RGB**, не baked RGB555. Library может быть>32,
  но карта по-прежнему32 slots. Editor Ctrl+I и Asset Browser читают ready PTX,
  validate + **byte-for-byte copy**, не WIC reconversion. Sky1024×512 принимается
  отдельным sky importer, не world converter. Browser folder cap256 сохранён.
- **Debug внутри XEX**, по умолчанию ON, toggle **L3+R3** edge, не Back (Back quit).
  `main_xsdk.c` берёт successful submitted cadence по monotonic clock, НЕ physics
  dt clamp. FPS EMA~0.5s; frame interval последний. CPU logic/build/submit scopes,
  actual indexed API calls/triangles в draw_indices, полный static world quads.
  Counts включают HUD/splits, не resolve/present. Нет GPU time/scan-out claims.
  Sample относится к предыдущему submitted frame; collection продолжается hidden.
- `panel.frag` + `host_main.c` mirror/`retro.h`: fixed RGB555 + ordered4×4 у
  opaque lit world после fog/flashlight. Raw HUD/menu/hands/panorama, observer,
  alpha FX/additive glow untouched. Нет affine UV/vertex jitter в первом эффекте.
- **Не добавлять** diagnostic render modes, игровой inspector, graphics menu,
  general colour tuning или fog-density work без новой задачи. Старый editor
  property Inspector не удалять: отказ касался новых diagnostics, не existing UI.

Исторические binaries0.6.0: Editor1107825B, Texture700228B, XEX815104B. SHA/факты —
`docs/verification/0.6.0/RESULTS.md`. Host10/10, ASan+UBSan10/10; Wine520portable,
CLI29, converter GUI22, editor PTX GUI16. Старые GUI78 — evidence0.5.1, не этот run.
Xbox/Xenia/native Windows10 execution/FPS **не проверены**. Пять прежних rldic
warnings остаются. Software shots подписаны, не hardware/performance captures.

## Не нарушать

- Игра остаётся **C / Xbox360 / XSDK / Xenos**, не менять движок/backend.
  Win32/OpenGL/WIC/COM — только PC authoring tools, не PowerPC link.
- SDK владельца готовый Linux x86_64 GCC15.3.0. **Не пересобирать GCC/SDK/FFmpeg**
  и не просить повторный upload без причины. `tools/toolchain.py` check/restore.
  Archive88661873B, SHA256
  `bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8`.
- Локальный WSL отложен владельцем: обе Windows optional features вернули
  0x800f080c на облегчённой Windows19045.3803. Missing components вероятны,
  но не доказаны enumeration/logs. Ничего на его Windows не исправлено.
  Разработка/сборка здесь разрешены; проверка XEX владельцем. Не превращать WSL
  в prerequisite для готового EXE/XEX и не выдавать Linux mocks за PS5.1 first-run.
- **Не регенерировать de_dust2_cs16.pmap** и не лечить engine геометрическим
  workaround. SHA `e735d17005948c69f03b9735f4abf2500c19dff3404343bf57eceebcdd79f07a`.
  Authored/source/deployed maps/assets сохранять. Staging — missing-only.
  Не заменять start.pmap скрыто, не мигрировать массово, не удалять uploads.
- Поставка — небольшой ZIP **прямо поверх корня** + matching code/docs/tests/
  binaries, не полный replacement project. SDK/существующие maps/settings в overlay не класть; только явно новый
  examples/lighting_lab.pmap разрешён отдельно от authored levels.
- H Point Edit/Shift-wide/V Subdivide сохранять. Radius Sculpt — только
  **Y-heightfield над XZ**, не walls/overhang/произвольный XYZ terrain.

## Завершённое основание / регрессии (историческая совместимость)

0.4: ramps4directions, Hollow boxes, displacement/Subdivide/Smooth,
texture/panorama PTX, SaveAs/F6 dependencies, START chooser/GPU lifetime.
0.5: **PMAP1/2/3 read / writer3**, convex mesh/rays/SAT/support, R Rotate,
Shift+X Clip closed caps, Shift+V Vertex/projected edges, Cylinder3–32/XYZ,
box-all-edge Bevel1–4, Shift+A Face/UV/Fit/World, shared atlas-safe mapping,
thumbnail/search/folder Asset Browser, Radius Raise/Smooth/Flatten, Eye/Lock/
fixed VisGroups editor-only. **Ramp Shift+R**, Cutaway defaultOFF, WorkY+3.2m.
Limits: convex512/192vertices/128faces/64indices-face. Rotate/Clip/Vertex world
solids only; Bevel все рёбра box, не arbitrary selected-edge CSG. Hull отвергает
interior vertices, не удаляет молча. F5 validation, F6 install, **не PIE/Xenia launch**.

Hotfix0.5.1 включён: authored Box без runtime-only snap/grow; cull только
закрытым реальным occluder, не open/skipped/heightfield. Box top=maxY exact,
floor tolerance1e-5 и bounded AABB correction. Точный верхний tunnel entry
30/60/120Hz PASS вместо18.313м ejection;32-check suite сохранён. Старый
T-tunnels-B.route ОБХОДИЛ upper tunnels. Не приписывать ему это покрытие.
6984-trajectory sweep0.5.1 —0horizontal anomalies, ordinary off-edge respawns
отдельно, не полное прохождение/no-falls claim. Evidence0.5.1 не переименовывать.

- Rotate/Clip/Bevel failures atomic; zero rotation восстанавливает primitive.
- `clip_rect` intersection[axis]=edge **точно**, иначе downhill probes терялись.
- GPU fences: **STATUS_SUCCESS**, не NT_SUCCESS; timeout не разрешает reuse.
- Shader normal = **TEXCOORD1**, не NORMAL. GLSL FragCoord только xy. Большие
  GameFrame/GPU buffers static, не на ~1MiB Xbox stack.
- Save/Undo не удаляют authored dependency files; existing different assets
  при copy/install не затирать. Runtime assets/map rollback остаются transaction.
- Exporter v1.1: обе Compression assemblies для PS5.1, own-partial cleanup;
  SDK/caches/logs/archives/.env/private-key types excluded, не полный backup.

## Команды

```bash
SHOTS=0 bash tools/host/build.sh
OUT=/var/tmp/xbuild/panelka-070-asan SHOTS=0 \
 EXTRA_CFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -funsigned-char -fno-pie -no-pie -O1' \
 bash tools/host/build.sh
bash tools/build_editor.sh        # готовый MinGW; ОБА PC EXE
bash tools/build.sh               # готовый XSDK, только title
python3 tests/staging_tests.py
# PANELKA_TEST_PWSH=/путь/pwsh python3 tests/toolset_tests.py
# PANELKA_TEST_PWSH=/путь/pwsh python3 tests/session_export_tests.py
```

Новые portable presentation checks — `tests/presentation_tests.c`; Windows
WIC/PTX/batch tests — `tests/texture_tests.c`. GUI/CLI repro harness —
`docs/verification/0.6.0/harness/README.md`. Дальше target smoke владельца или
новая согласованная задача, не автоматическое добавление entities/режимов.
