# Сборка PANELKA0.7.0 — Xbox и PC tools раздельно

## Готовое обновление: rebuild не нужен

`PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip` распаковывается прямо в корень проекта0.5.0
или0.5.1/0.6.0 с заменой. Cumulative hotfix0.5.1 включён. Готовые Editor/Texture EXE и XEX
внутри; existing maps/PTX/SDK/settings не заменяются.
Есть только новый independent examples/lighting_lab.pmap, не authored levels/. Закрыть программы,
сохранить старые binaries/свой fork для rollback. Отдельно deployed XEX тоже
обновить и полностью перезапустить. [Инструкция](../UPDATE-0.7.0-RU.txt).

**Editor, Texture Tool и готовый XEX не требуют WSL/SDK.** SDK нужен лишь для
пересборки игры. Владелец отложил локальный WSL на своей облегчённой Windows;
это обновление не исправляет optional Windows components/SETUP.

## 1. Xbox360 / XSDK

C17, прежний CMake/XSDK/Xenos backend, PowerPC big-endian/VMX128.
TitleID **0x50414E4C**, version C/CMake0.7.0 / XEX0.7.0.0.

```bash
bash tools/preflight.sh
bash tools/build.sh
python3 tools/check_xex.py release/panelka.xex
```

Используется **готовый** owner SDK Linux x86_64 GCC15.3.0, не новый compiler.
Archive ищется в `toolchain/`, затем соседнем `../toolchain/`; можно задать
`PACK=/путь/xsdk-toolchain.tar.zst bash tools/build.sh`. SHA проверяется по
`toolchain/manifest.json`. Installed cache — `/var/tmp/xbuild`, application build
— `/var/tmp/xbuild/panelka-bld`. При отсутствии host library скрипт останавливается,
не запускает SDK/FFmpeg rebuild. Existing partial SDK не затирается.

Обычные build/check/restore scripts не вызывают `setup_toolchain.sh`. Для Windows
запуска Linux toolchain обычно нужен WSL; советы по первоначальной установке —
[WINDOWS10.md](WINDOWS10.md), но Linux/pwsh mocks не доказывают native first-run.
Для editor/converter этот путь вообще не нужен.

**Свежая сборка0.7.0:**831488B XEX, check_xex PASS. GCC/glslang/libxsc/libxsdk
не изменились относительно исходного archive. Пять старых xenia_scan rldic
warnings остаются — это не доказательство запуска в Xenia/на консоли.
Hashes/логи — [STATUS](STATUS.md), [verification/0.7.0](verification/0.7.0/RESULTS.md).

Поставка игры: `panelka.xex` + `levels/*.pmap` и `levels/assets/` рядом. После
замены XEX нужен полный restart title/Xenia. Supported map/asset edits потом
снова data-only, START/Y/A. Staging добавляет только отсутствующее, не заменяет
авторские deployed maps/assets. Не переименовывать Workshop в start скрыто.

## 2. Windows x64 Editor **и отдельный Texture Tool**

Готовые `release/PanelkaEditor.exe` и `release/PanelkaTexture.exe` используют
системные Win32/COM/WIC DLL; editor дополнительно OpenGL. Нет .NET/Python/SDK
runtime dependency. В stripped Windows системные компоненты должны присутствовать.

На native Windows для rebuild: **CMake≥3.25 + MinGW-w64 GCC в PATH**, затем
`editor/build_windows.cmd`. Он собирает/тестирует оба PC EXE, копирует их в
release и missing-only stages maps через robocopy. MSVC-путь не заявлен.
Закрыть оба EXE перед заменой.

Linux → Windows с существующим MinGW:

```bash
bash tools/build_editor.sh
# WIN_CC=x86_64-w64-mingw32-gcc-posix JOBS=2 bash tools/build_editor.sh
```

PC cache — `/var/tmp/xbuild/panelka-editor-win`, **не** Xbox build directory.
Win32/WIC/COM source/links существуют только в non-XSDK CMake branch. При
`xsdk_add_xex` собирается только title/core/shaders. Конвертер не включает SDK,
PNG decoder для Xbox или новый игровой backend.

Запуск: `START_EDITOR.cmd`, **`START_TEXTURE_TOOL.cmd`**.
CLI editor:
```text
PanelkaEditor.exe --validate levels\tool_yard.pmap
PanelkaEditor.exe --roundtrip input.pmap output.pmap
```
`--validate` проверяет schema/assets/engine budgets; `--roundtrip` переносит
зависимости, но CLI PMAP output не является GUI atomic-save API.
Texture CLI/формат/лимиты — [TEXTURE_TOOL.md](TEXTURE_TOOL.md).

## 3. Host tests / software renderer

Нужны GCC/CMake≥3.25. Python/Pillow — для visual/CLI harness, не runtime.

```bash
SHOTS=0 bash tools/host/build.sh
OUT=/var/tmp/xbuild/panelka-060-asan SHOTS=0 \
 EXTRA_CFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -funsigned-char -fno-pie -no-pie -O1' \
 bash tools/host/build.sh
/var/tmp/xbuild/hostbuild/panelka-host --map levels/workshop.pmap inspect
/var/tmp/xbuild/hostbuild/panelka-host --map levels/tool_yard.pmap mapshot /tmp/yard.ppm
python3 tests/staging_tests.py
# PANELKA_TEST_PWSH=/путь/pwsh python3 tests/toolset_tests.py
# PANELKA_TEST_PWSH=/путь/pwsh python3 tests/session_export_tests.py
```

Native11/11 CTests, sanitizer11/11. Windows CMake содержит также WIC texture-tests:
12registered commands явно выполнены через Wine, не native Windows ctest.
591checks, current Texture CLI29, lighting GUI40.
[Harness README](verification/0.7.0/harness/README.md) даёт воспроизведение.

`host_main.c` — software mirror того же GameFrame/shader, не пользовательский
PC runtime. Shots от него не подтверждают Xenos output/real FPS. Debug stats
в XEX берутся backend measurements, не из software timings или physics dt.

## 4. Упаковка / передача

`tools/package.py` создаёт **полный** проект с wrapper directory, не root overlay:

```bash
python3 tools/package.py --output ../PANELKA-0.7.0-full.zip
# Только при необходимости включить существующий owner archive БЕЗ изменений:
python3 tools/package.py --with-toolchain ../toolchain/xsdk-toolchain.tar.zst \
  --output ../PANELKA-0.7.0-full-with-sdk.zip
```

Не использовать этот full ZIP с заменой поверх единственных authored maps.
Текущая поставка — отдельный cumulative root overlay с `UPDATE-0.7.0.sha256`;
его verifier — `verification/0.7.0/harness/verify_overlay.py`, исходная база —
реальный `PANELKA-0.5.0.zip`, optional prior — доставленный root hotfix0.5.1 или update0.6.0.
Overlay не содержит existing maps/assets/SDK/settings, только новый
examples/lighting_lab.pmap. PMAP4 требует matching нового XEX.
Воспроизведение overlay (не full package):

```bash
python3 tests/package_update_tests.py
python3 tools/package_update.py --baseline ../PANELKA-0.5.0.zip \
  --output ../PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip
```

Existing output/partial не затираются автоматически. Проверка поверх обеих баз —
[Harness README](verification/0.7.0/harness/README.md). Packaging ничего не
скачивает/компилирует. SDK payload не регенерируется.

Перенос текущего состояния в новый чат: **PACK_FOR_AGENT.cmd** → свежий exports/
ZIP + **NEXT_SESSION_RU.txt**. External maps/assets и SDK передаются отдельно.
Exporter — source transfer, не полный backup и не автоматический secret scanner.
