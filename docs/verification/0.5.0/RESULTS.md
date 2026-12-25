# Verification — PANELKA 0.5.0 / 2026-12-24

Эти результаты относятся к текущим0.5 source и binaries ниже.
Текстовые Wine-логи сохранены с нормализованными LF line endings, без изменения содержания. Предыдущие
verification/0.4.0 и delivery ZIP0.4 — отдельная история, не relabel.

## Artifacts и среда

- `release/PanelkaEditor.exe`:1095014bytes,
  SHA256 `e66c1ed9c3eca26aa727c226264fa56cdab55fb930d295925674f8a673f43bdd`.
- `release/panelka.xex`:811008bytes,
  SHA256 `3d2c60b87e396b0889105280c3262e3c11f8ab562888bc91ff60a2a2bf20ee8a`.
- Version0.5.0 / XEX0.5.0.0, TitleID0x50414E4C. MinGW14-posix x64, native GCC14.2,
  Wine10, Xvfb1600×1000(:99), Mesa25.0.7 OpenGL4.5 compatibility.
  [environment.txt](environment.txt). Linux PowerShell7.4.6 только для QA.
- Готовый owner SDK GCC15.3/XSDK использован без rebuild. Пин archive88661873bytes/
  SHA256bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8;
  3584tar entries streamed read-only, GCC/glslang/libxsc/libxsdk archive vs installed
  hashes equal после финальной игры: [sdk-unchanged.txt](sdk-unchanged.txt).

## Таблица проверок

| Область | Результат | Лог |
|---|---|---|
| Native build + CTest | **8/8 PASS** | [host-build.txt](host-build.txt) |
| Convex/UV/editor regression | **119/0** | [host-solid-tests.txt](host-solid-tests.txt) |
| ASan+UBSan+unsigned-char | **8/8 PASS** | [sanitizer-build-tests.txt](sanitizer-build-tests.txt) |
| Windows build + release staging | PASS | [windows-build.txt](windows-build.txt), [editor-build-stage.txt](editor-build-stage.txt) |
| Wine solid / feature / format / runtime | **119+133+78+28 PASS** | windows-{solid,feature,level,runtime}-tests.txt |
| Wine original gameplay | **28+28 PASS** | [windows-original.txt](windows-original.txt), [windows-external-original.txt](windows-external-original.txt) |
| Wine Tool Yard load |15brushes/8entities/1921quads, spawn grounded | [windows-tool-yard.txt](windows-tool-yard.txt) |
| Windows Tool Yard roundtrip | PMAP3 +3copied PTX byte-identical | [windows-roundtrip.txt](windows-roundtrip.txt) |
| Release executable GUI phase1 / phase2 | **50+28 recorded checks PASS** | [gui-phase1.txt](gui-phase1.txt), [gui-phase2.txt](gui-phase2.txt), JSON siblings |
| Original software render pairs | **12/12 PASS** outside source badge | [original-renders.txt](original-renders.txt) |
| Toolset / exporter / missing-only staging | **17+7+4 PASS** | toolset-tests.txt / session-export-tests.txt / staging-tests.txt |
| XSDK game / XEX2 structural check | PASS | [xbox-build.txt](xbox-build.txt) |

414 portable checks =119+133+78+28+28+28; GUI checks — отдельный счёт, включая
repeated saved-file-exists checks. Это не414/78 hardware test cases.
Native CTest также включает Feature Yard и Tool Yard inspect как отдельные tests.
Sanitizer build использовал leak/halt-on-error и no-PIE для стабильного startup;
все suites исполнялись, не только компиляция.

## Что именно покрывает новый portable suite

`tests/solid_tests.c` построен без Win32 и также собран под Windows:
- real box/ramp conversion, oblique capped split/volume conservation;
- Cylinder3…32XYZ, requested bounds и empty former-AABB corners;
- Bevel1…4segments, hull edit/interior rejection, invalid polygon indices;
- snapshot-relative Rotate/zero-net primitive restoration, Undo/Redo, multi-object
  failure on later solid, Bevel/Clip full rollback и stable ID allocator;
- one-face assignment/Fit/World, zero-scale rejection, atlas-safe UVs;
- exact PMAP3 vertices/UV/flags roundtrip; malformed NaN/out-of-range/missing/
  reversed/self-crossing/open/orphan/duplicate polygon, UV/editor records;
- stable displaced UV axes/Fit, finite Clip planes, real oblique contact normal;
- radius Raise/Smooth/Flatten/one Undo, retained point edit/Subdivide;
- game API rotated-ramp load/ascent/descent/jump/landing/high-side collision;
- legal-but-too-dense UV map budget refusal and last-good convex/player retention.

Добавленная при проверке регрессия: clip_rect intersection округлялся чуть в сторону
и zero-area point floor query мог пропасть при повторном clipping той же координаты.
На rotated ramp получались15airborne ticks при спуске. Теперь clipped coordinate
принудительно равен plane edge; **1681 analytical point probes PASS, downhill
0airborne**. Это исправление engine, не ослабление порога теста.

Первый GUI invalid-edge assertion ранее целился точно на диагональную границу
hull — такой5-face solid допустим. Тест уточнён до строго interior-deformation;
rejection теперь проверен, валидная boundary geometry не запрещалась искусственно.

## Реальное UI, не только вызовы model API

Финальный запуск — именно `release/PanelkaEditor.exe` с новым disposable fixture
root `/var/tmp/panelka-05-final-gui`. Win32 driver читает controls через WM_GETTEXT;
XTest/xdotool делает реальные mouse drags. Сохранённые PMAP парсятся независимо,
затем загружаются shared runtime. [Harness/предусловия](harness/README.md).

Phase1: Scene→Inspector, pointer Rotate/Undo/Redo, two capped Clip solids/oneUndo,
projected-edge move, invalid interior drag, Face UV/Fit/World, map thumbnails/search/
face-only material, Cylinder/Bevel/Undo, Eye/Lock/VisGroups independent of game flags,
radius brush/oneUndo/Subdivide, F5 и host load.

Phase2: folder path/2PNG thumbnails, corrupt PNG skip и no recursion; missing folder
retains thumbnails; search/face-only WIC import/PTX and unchanged source hashes;
invalid UV/Bevel/Cylinder/Rotate/radius rejection; negative numeric Rotate/Undo;
radius Strength; **H single-point и Shift-wide**; Smooth peak reduction; Flatten
valid surface; Cutaway ON/OFF no game flags; exact Save/Open and F5/runtime.
Flatten GUI check подтверждает сохранение изменённой валидной surface; numerical
flatten target отдельно проверяет portable suite, а не только screenshot.

Tool Yard отдельно Open/F5: [tool-yard-f5.txt](tool-yard-f5.txt),1921quads.
Screenshots `shots/tools/` визуально просмотрены: настоящие Wine GUI и host renders,
не mockups и **не screenshots Xbox**. Cutaway ON подписан Y>3.20m; OFF возвращает top.

## Сохранность и оригинал

Все9 pre-existing source maps/assets и9deployed copies сравнивались с0.4 HEAD
`085aae66678b041a1464bb48d9baaf6ced2df2e5`: совпали побайтно. Оба shaders unchanged.
Добавлены только Tool Yard source/deployed copies, reused existing PTX.
Original campaign1881/100/7430details, Workshop38/16, Feature Yard31/11 сохранены.

12 current embedded-vs-original-PMAP render pairs:489 намеренно разных source-label
pixels внутри x[640,1230),y[124,165) и **0** отличий снаружи в каждой паре.
Это не full-frame equality. Script для повтора — `harness/original_renders.py`.

## Reproduce builds

```bash
SHOTS=0 bash tools/host/build.sh
OUT=/var/tmp/xbuild/panelka-features-asan SHOTS=0 \
 EXTRA_CFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -funsigned-char -fno-pie -no-pie -O1' \
 bash tools/host/build.sh
bash tools/build_editor.sh
bash tools/build.sh
PANELKA_TEST_PWSH=/path/pwsh python3 tests/toolset_tests.py
PANELKA_TEST_PWSH=/path/pwsh python3 tests/session_export_tests.py
python3 tests/staging_tests.py
```

Готовые ZIP проверяет `harness/verify_packages.py`: CRC, every-file manifest/SHA,
safe paths, pinned apps/original maps, source/deployed identity, Tool Yard PMAP3,
PTX dependencies и original SDK payload. Он ничего не собирает/распаковывает из SDK.
Результат доставки/SHA архивов — внешние `PANELKA-0.5.0-VERIFY.txt` и
`PANELKA-0.5.0-SHA256.txt`, чтобы не создавать circular archive checksum.

## Не заявляем

**Actual Xbox360, запуск этого XEX в Xenia, native Windows10/PS5.1/WSL first-run
и native robocopy здесь не проверялись.** Xenia scan даёт5rldic skip warnings
(plan_area2/xsdk_display_open2/_dtoa_r1); это не linker failure/console acceptance.
Portable frame budgets не гарантируют FPS. GUI F6 negative conflict/missing-source
и Save As missing-source не добавлены в этот run. Historical0.4 F6 positives не
выдаются за свежий0.5 GUI test. Hardware checklist и ограничения — STATUS.md.
