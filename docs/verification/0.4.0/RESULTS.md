# PANELKA 0.4.0 — проверка результата

**Дата: 2026-12-24.** Разработка поверх `a28e312`, не замена существующей игры.
Код и shipped binaries относятся к этому этапу; функциональный код игры/редактора после
последних build не менялся (только EOF whitespace в одном файле). Позднее добавлены документация/evidence harness. Git log показывает итоговый commit.

Windows text logs ниже нормализованы CRLF→LF без изменения строк вывода.

## Артефакты

| Файл | Bytes | SHA-256 |
|---|---:|---|
| release/PanelkaEditor.exe | 974635 | d7eb3f4c54594f63b264885e4e71525c7a37faab74d5756225ceccdd9d8d6a06 |
| release/panelka.xex | 782336 | 0ae63cea6ba8e35e65d27e8dc153ba7ec711203fe7099e54cb1673cee76f197d |

Все карты и зависимости совпадают между `levels/` и `release/levels/` на момент
поставки. Исходные start/Workshop также совпадают с baseline, не перегенерированы:

- start.pmap: `fdadafb28cab7e90db1e9aa50534d91cf4337ff46002ce70231ab89c33ef0d57`
- workshop.pmap: `c1c445262f4d95c93b0d347044f35d1cac847f5c436cb32d6d049bc74aeb92a6`

[artifact-integrity.txt](artifact-integrity.txt) — размеры/хэши binaries/maps/assets;
[environment.txt](environment.txt) — инструменты и editor DLL imports.

## Проверки, которые реально выполнены

| Среда / проверка | Итог | Сохранённый вывод |
|---|---|---|
| Native Linux/GCC14.2, Release-with-debug CTest | **6/6 PASS**, 2.02 s | [host-ctest.txt](host-ctest.txt), [host-build.txt](host-build.txt) |
| Новые geometry/assets/menu checks | **133 PASS, 0 fail** | [host-feature-tests.txt](host-feature-tests.txt) |
| ASan + UBSan + unsigned-char | **6/6 PASS**, 5.42 s | [sanitizer-build-tests.txt](sanitizer-build-tests.txt) |
| MinGW14 x64 Windows build | PASS | [editor-build.txt](editor-build.txt) |
| Windows binaries через Wine10 | **295 checks PASS** | файлы ниже |
| Реальный editor GUI через Wine/OpenGL | **22 + 12 checks PASS** в двух последовательных scripts | [gui-smoke.txt](gui-smoke.txt), [gui-failures.txt](gui-failures.txt) |
| Current embedded/external original render comparison | **12/12 PASS** вне source badge | [original-renders.txt](original-renders.txt) |
| Готовый GCC15.3/XSDK → PowerPC/XEX + structural check | PASS | [xbox-build.txt](xbox-build.txt) |
| SDK archive vs installed после последней сборки | **4/4 artifacts unchanged**, archive SHA matches | [sdk-unchanged.txt](sdk-unchanged.txt) |
| Toolset/Windows launcher unit/mock tests | **17 PASS** | [toolset-tests.txt](toolset-tests.txt) |
| Fresh-project exporter v1.1 regression | **7 PASS** | [session-export-tests.txt](session-export-tests.txt) |
| Missing-only maps/assets staging | **4 PASS** | [staging-tests.txt](staging-tests.txt) |

Шесть CTests: engine-features, format-and-editor, external-runtime,
feature-yard-runtime, original-gameplay, external-climb-gameplay. Assertion counts
в пяти переносимых suites: 133 + 78 + 28 + 28 + 28 = **295**; отдельный шестой
smoke действительно загружает Feature Yard через общий runtime. Эти же portable
Windows executable suites запускались под Wine, а не только компилировались:

- [windows-feature-tests.txt](windows-feature-tests.txt): 133
- [windows-level-tests.txt](windows-level-tests.txt): 78
- [windows-runtime-tests.txt](windows-runtime-tests.txt): 28
- [windows-original.txt](windows-original.txt): 28
- [windows-external-original.txt](windows-external-original.txt): 28
- [windows-yard.txt](windows-yard.txt): 31 brushes / 11 entities / 1664 engine quads
- [windows-feature-roundtrip.txt](windows-feature-roundtrip.txt): Windows roundtrip
  Feature Yard побайтно равен source; copied PTX затем загружены host runtime.

133 feature assertions включают настоящее движение игрока вверх/вниз по всем
четырём рампам, прыжок/приземление/нижнюю и высокую стороны; полый collision
volume; 361 ray/triangle samples displacement и проход по округлённому рельефу;
Subdivide/Smooth/history/deep ownership; endian-independent PTX и safe paths;
last-good rollback после реального mesh-budget failure с broken boards,
pickup near-state и train offset; paused catalogue/request/error/cancel/cap.
Отдельная regression сохраняет прежнюю семантику X checkpoint respawn с предметом
и счётчиком deaths, вместо ошибочного full reset во время незавершённого уровня.

## GUI: что означает «проверено»

Windows `release/PanelkaEditor.exe` работал под **Wine10, Xvfb 1600×1000,
Mesa25.0.7 OpenGL4.5 compatibility**. Driver отправляет настоящие Win32 commands,
выбирает controls, заполняет modal dialogs. Sculpt — настоящий XTest pointer drag,
не прямой вызов `ed_sculpt_drag`. Состояние проверяется по сохранённому PMAP/PTX,
GUI title/list и modal error text. Это **34 assertions в связанных сценариях**,
не 34 независимых свежих запуска и не physical-key test каждого accelerator.

Позитивный сценарий: Hollow→save/backup→Undo/Redo→Ramp/direction→Displacement→
mouse sculpt→Subdivide9²/17²→Undo/Redo→WIC PNG import/material→panorama/yaw→
Save As с dependencies→F6 с сохранением authoring path.
Затем edge-сценарий: corrupt PNG, maximum-grid refusal, Smooth+Undo, sky removal
без удаления файла+Undo, conflicting Save As, missing-asset Open, future-version
Open, F5 shared validation, reopen installed map с разрешением dependencies.

Оба итоговых scripts выполнены **свежим непрерывным запуском**, без продолжения
после state-dependent harness failure. Старые частичные GUI логи не являются
итоговым evidence. [JSON positive](gui-smoke.json) / [JSON edges](gui-failure-checks.json).
Editor был закрыт штатно, process exit0.

[harness/](harness/README.md) содержит записанные session scripts, UI driver source
и маленькие исходные test images; это не универсальный headless CI runner.

### Изображения

`shots/features/editor-yard.png`, `editor-displacement.png`, `editor-ramp.png` —
**настоящие GUI screenshots Wine/OpenGL**, визуально просмотрены после capture.
`yard-ground.png`, `yard-overview.png`, `yard-mound.png`, `map-menu.png` —
**host software renderer**, не снимки Xbox и не макеты интерфейса.

12 comparison pairs созданы **одним текущим renderer**, embedded builder против
PMAP1 original. Маска только provenance badge: x∈[640,1230), y∈[124,165).
Все 489 отличающихся pixels каждой пары внутри неё; снаружи отличий нет.
Это не сравнение с прежним executable и не доказательство hardware acceptance.
Хэши временных PPM и точные границы записаны в original-renders.txt.

## Воспроизведение portable проверок

Из корня проекта, готовые host tools; SDK для этого не нужен:

```bash
SHOTS=0 bash tools/host/build.sh
/var/tmp/xbuild/hostbuild/feature-tests
OUT=/var/tmp/xbuild/panelka-features-asan SHOTS=0 \
 EXTRA_CFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -funsigned-char -fno-pie -no-pie -O1' \
 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
 bash tools/host/build.sh
python3 tests/staging_tests.py
PANELKA_TEST_PWSH=/путь/pwsh python3 tests/toolset_tests.py
PANELKA_TEST_PWSH=/путь/pwsh python3 tests/session_export_tests.py
```

PowerShell в этих тестах — **pwsh7.4.6/Linux с mock wsl.exe**, не Windows5.1.
`-fno-pie -no-pie` выбран для стабильного ASan startup в этой Linux-среде,
не меняет Xbox flags. MinGW/Wine setup и native Windows инструкции — BUILD/EDITOR.

Original comparison можно повторить `panelka-host shots <dir>` и
`panelka-host --map levels/start.pmap shots <другой-dir>`; сравнить каждый PPM
после применения указанной маски. Не путать renderer regression с FPS benchmark.

## SDK и XEX

`sdk-unchanged.txt` получен новым **read-only streaming** сравнением исходного
88,661,873-byte archive с установленными GCC/glslang/libxsc/libxsdk после финальных
сборок. Все совпали, 3584 tar entries, manifest archive SHA совпал.
SDK/compiler/FFmpeg rebuild не запускался; build log явно это указывает.

Сохранились пять `xenia_scan` warnings о пропускаемых `rldic` в plan_area,
xsdk_display_open и _dtoa_r. XEX собран, check_xex PASS. Это не объяснение
поведения чужой установки Xenia и не повод регенерировать SDK.

## Не проверено здесь

- **Xbox360 hardware**: runtime startup, controller input, repeated GPU map/sky
  switching, audio, performance и реальные textures/endian upload.
- **Xenia execution нового XEX**: здесь только build/structural scan.
- **Native Windows10/PowerShell5.1/WSL first-run**, native MinGW build/robocopy.
  Fix exporter с обеими Compression assemblies сохранён, но повторное native
  подтверждение владельцем ещё не получено.
- GUI F6 **negative** conflict/missing-source и Save As **missing-source** paths
  отдельно не прогонялись. Positive F6, conflicting Save As и missing-asset Open
  проверены. Не расширять эти утверждения на все возможные filesystem failures.

Чеклист настоящей консоли/ПК — [../../STATUS.md](../../STATUS.md).
Ограничения данных/инструментов — MAP_FORMAT / EDITOR. Архивы дополнительно
проверяются на CRC, MANIFEST SHA, binary/map identity и dependency completeness;
итоговые hashes самих ZIP — в sidecar checksums рядом с поставляемыми архивами.
