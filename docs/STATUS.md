# Состояние — PANELKA 0.7.0 / 2026-12-24

## Поставка

**`PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip`** — cumulative **root overlay**:
matching source/tests/docs + Editor/Texture EXE + XEX. Основание0.5.0/0.5.1/0.6.0;
исправления0.5.1 и возможности0.6 включены. Закрыть tools/title, распаковать
**прямо в корень**, отдельно заменить действительно запускаемый XEX и полностью
перезапустить title. [UPDATE-0.7.0-RU.txt](../UPDATE-0.7.0-RU.txt).

Нет существующих `levels/`, textures, SDK или settings. Единственная карта в
update — **новая независимая `examples/lighting_lab.pmap`**, не замена authored
map/Workshop/start/Dust2. Старые карты не нужно мигрировать/пересохранять.
Готовые EXE/XEX не требуют WSL/SDK/SETUP. SDK нужен только для rebuild игры.

## Реализовано: освещение

- Один **Sun** со стрелкой **направления распространения света**. Положение
  entity — только anchor; не нужно физически ставить её над всей картой.
- Sun RGB/intensity и **отдельные Ambient RGB/intensity** в правой панели.
  **«Направить / Point At…» → клик карты**, normalized direction, Escape cancel.
- **Lighting → Bake**: PC worker по immutable snapshot, этапы/прогресс/Cancel;
  render/validation/изменения документа заблокированы до join. Cancel/ошибка
  сохраняют прежний bake; успешная публикация — один Undo.
- **Настоящий отдельный lightmap atlas** с BVH-visibility shadows от Sun и point
  lights, включая thin blockers/ramps/convex/displacement. Ambient с local AO,
  **не radiosity, не multi-bounce GI**. Нет динамических shadow maps.
- **Baked preview внутри Editor**, GL1.1 multipass; тот же atlas сохраняется
  **внутри PMAP4** и читается XEX. Не расходует32 texture slots, не отдельный PTX.
  Editor не повторяет game fog/flashlight/RGB555 и не эмулирует Xenos/display gamma.
- Геометрия/источники/Ambient/scale → **STALE / REBAKE REQUIRED**. Старый payload
  остаётся для Undo, но не считается текущим. Actual emitted topology проверяется
  даже при выключенном preview; F5/engine load сообщают mesh mismatch. F6
  предупреждает перед установкой stale/missing/mismatched освещения.
- Runtime fallback: **unshadowed Sun** при missing/stale/mismatched bake;
  карты **без Sun сохраняют прежнее vertex lighting**. Никаких скрытых map fixes.
- До2048²/16MiB atlas,1-luxel gutters,4sun rays +6local ambient rays/luxel,
  metres/luxel.125…4 (default.5). Большой/dense bake может не поместиться: ошибка
  вместо silent truncation. Intensities в pixels ограничены0…2 на канал.

**Пошагово/лимиты: [LIGHTING.md](LIGHTING.md)**. Gameplay/cart и playtest отложены.
F5/F6 — validation/install, **не** embedded Play и не запуск Xenia.

## Сохранённое основание

- C/Xbox360/**XSDK/Xenos**, прежний TitleID **0x50414E4C**; Win32/WIC/OpenGL
  только PC tools. Offline baker/BVH исключён из Xbox `PANELKA_RUNTIME_ONLY`.
- R Rotate, Shift+R Ramp, Shift+X Clip, Shift+V Vertex, Cylinder/box-all-edge Bevel,
  Face UV/Fit/World, Hollow, Eye/Lock/VisGroups. **H Point Edit, Shift-wide и
  V Subdivide сохранены**, Radius Sculpt — только Y-heightfield над XZ.
-48 Undo/Redo, atomic Save/.bak, dependency-aware Save As/F6 и START chooser.
  PMAP1–4 read; writer4 только для Sun/bake/custom lighting, иначе3.
  PMAP file cap64MiB; geometry/grid/range budgets прежние, не гарантия FPS.
- **Отдельный `PanelkaTexture.exe`**: batch/Area/Nearest/worker/Cancel/CSV;
  ready PTX strict validate + byte-copy в editor, library>32/map32slots.
  World PTX opaque64², sky1024×512 отдельно. [TEXTURE_TOOL.md](TEXTURE_TOOL.md).
- Debug **в XEX**, defaultON, **L3+R3** toggle, **Back quit**. Successful submitted
  cadence/frame/CPU logic/build/submit/actual indexed calls/triangles/full world
  quads. CPU scopes **не GPU time**, cadence **не доказанный scan-out**.
- Fixed RGB555+ordered4×4 у opaque lit world после flashlight/fog; HUD/raw/hands/
  panorama/observer/FX/glow semantics сохранены. Нет нового graphics menu,
  fog-density work, diagnostic render modes или игрового inspector.
- Hotfix0.5.1: authored Box bounds без render-only snap/grow, conservative cull,
  exact maxY/floor tolerance/bounded response. Исторические tunnel/trajectory
  результаты не объявляются новым hardware run. [0.5.1](verification/0.5.1/RESULTS.md).

## Matching binaries0.7.0

| Файл | Размер B | SHA256 |
|---|---:|---|
| `release/PanelkaEditor.exe` | 1160028 | `057350f04c671cfc32241ea14943ef24ea39746934a8904b6a42126586396232` |
| `release/PanelkaTexture.exe` | 925391 | `35702d9de1691323c38478df92e056522757936d1dcc284225cec7ca0c5cd3fc` |
| `release/panelka.xex` | 831488 | `9fe5113fcce712ab7daeec5d9b1925ede4e6599594d6de0cde9c0b0b5858bc47` |

C/CMake0.7.0, XEX0.7.0.0. Current manifest — `UPDATE-0.7.0.sha256`.
`HOTFIX-0.5.1.sha256` и `UPDATE-0.6.0.sha256` — historical delivery snapshots,
не проверка изменённого0.7 дерева. Сами ранее переданные ZIP не заменялись.

## Свежая проверка0.7.0

- Native **11/11 CTests**, **ASan+UBSan+unsigned-char11/11**.
- Lighting **67/67**: реальные shadows/тонкая4см slab/overhang/ramp/convex/warped
  displacement, moving exclusions, gutters/determinism, PMAP4 roundtrip,
  stale/topology rejection, cancellation4phases/shared Undo, limits/malformed data.
  Измерение slab: shadow red **.10980**, exposed **1.01961** (irradiance).
- Presentation **31/31**: прежние HUD/RGB555/alpha semantics + bilinear lightmap,
  raw ignores stray UV, flashlight в baked shadow,56B layout/lightUV offset48.
- Windows test EXEs через Wine: **12/12 commands**, **591 passed /0failed**,
  включая lighting67, presentation31, texture47, hotfix32, solid119,
  feature133, format78, runtime28 и обе прежние gameplay regression suites28+28.
  Это не новый playtest/изменение gameplay и не native Windows CTest.
- **Реальный Editor EXE под Wine/Xvfb:40/40 GUI checks.** Inspector fit1120×720,
  exact no-op Apply, Sun/Ambient/Point At/Escape, real bake/preview pixel change,
  stale/geometry/bake Undo/Redo, Save/SaveAs/reopen/F6, topology warning/repair,
  progress/Cancel/progress-close/main-close, busy lock, first Sun в PMAP3 fixture.
- Current separate Texture EXE **29/29 CLI**; texture core47/47 выше. Historical
  converterGUI22/editorPTXGUI16 остаются evidence0.6, не засчитаны как новый run.
- Staging **4/4**, toolset **17/17**, session exporter **7/7**, update packager **7/7**.
  pwsh/Linux harness — не native PS5.1/WSL acceptance.
- Xbox build и `check_xex` **PASS** готовым SDK. **Пять skipped-rldic warnings**:
  plan_area×2, xsdk_display_open×2, _dtoa_r×1. Xenia results through them unreliable.
- **26/26 protected baseline files unchanged**, плюс отдельный read-only SHA
  check original Dust2. Source/deployed maps/assets, SDK archive/components и
  delivered0.6ZIP не менялись. Dust2 out of scope, не запускалась/пересоздавалась.

Подробности/репро/подписанные captures:
**[verification/0.7.0/RESULTS.md](verification/0.7.0/RESULTS.md)**.

## Непроверенное / target smoke владельцем

**Новый XEX на Xbox360/Xenia, native Windows10, GPU/performance/display gamma,
controller/TV readability и native PS5.1/WSL first-run здесь не проверены.**
Все screenshots подписаны Wine/Xvfb, не console captures. Сборка не заменяет
hardware acceptance; budgets не обещают FPS и не гарантируют большой bake.

Проверять сначала новую lighting scene: открыть/save-copy → Sun/Point At → Bake
→ Save/F6 → загрузить эту же PMAP новым XEX. На консоли сравнить реальные тени,
возврат к другой неизменённой карте, HUD и переключение карт. Не обходить дефекты
пересозданием authored карт и не добавлять gameplay/Play вместо lighting fixes.

Готовый SDK archive88661873B, SHA
`bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8`.
SDK/GCC/FFmpeg **не пересобирались**. Локальный WSL отложен владельцем после
DISM0x800f080c; проблему Windows этот update не исправляет и не делает WSL
обязательным для готовых файлов.
