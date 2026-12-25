# 0.5 GUI / release evidence harness

Скрипты управляют настоящим Windows editor через Win32 controls и XTest pointer.
Это **environment-dependent evidence harness**, не обещание portable headless CI.
Исходные пользовательские maps/assets никогда не используются как test outputs.

## GUI prerequisites

Linux, Wine10 x64 с working WIC/COM/shell, Xvfb1600×1000(:99), Mesa compatibility
OpenGL, Python3, xdotool, ImageMagick `import`, готовый MinGW-w64 и native host.
Wine/MinGW/Xvfb/pwsh runtimes **не включены** в delivery ZIP. На другом DPI/layout
проверьте pointer coordinates; timeout/fixed waits рассчитаны на эту QA-сессию.
Закрыть другие PanelkaEditor, чтобы FindWindow управлял единственным экземпляром.

Создать **новый отдельный** writable fixture root (пример `$QA`), с:

```text
$QA/
  ui05.exe
  gui/start.pmap       ← копия harness/gui-start.pmap
  images/stone.png     ← копия levels/assets/yard_sandstone.png
  images/sand.png      ← копия levels/assets/yard_sand.png
```

Не очищать произвольную authoring-папку ради повторного теста. Phase1/2 отказываются
использовать уже существующие output names. `images/broken.png` и nested fixture
создаются phase2 только внутри этого выделенного root.

```bash
x86_64-w64-mingw32-gcc-posix -municode -static -Ieditor \
 docs/verification/0.5.0/harness/ui05.c -o "$QA/ui05.exe"
export PANELKA_GUI_QA="$QA" DISPLAY=:99
export WINELOADER=/path/to/working/wine64
export PANELKA_HOST=/var/tmp/xbuild/hostbuild/panelka-host
# WINEPREFIX/WINEDLLPATH/LD_LIBRARY_PATH — как требует ваша установленная Wine.
# Запустить release/PanelkaEditor.exe с Windows-путём к $QA/gui/start.pmap.
QA_OUTPUT=gui-authored.pmap python3 docs/verification/0.5.0/harness/gui_phase1.py
QA_OUTPUT=gui-assets.pmap python3 docs/verification/0.5.0/harness/gui_phase2.py
```

Используйте один editor process; scripts сами открывают disposable fixture через
Open. Счёт50+28 включает repeated saved-file-exists checks. JSON/results/screenshots
пишутся в `$QA`. Phase2 использует helper definitions phase1 без запуска его scenario.
Win32 controls text читается WM_GETTEXT, не cross-process GetWindowTextW; file dialog
filename — вложенный Edit. Controls/commands из текущего `editor/commands.h`.

`make_tool_yard.c` — одноразовый авторский generator нового sample. Он **отказывается
перезаписывать** существующий output. Для теста указывайте только новый filename,
не запускайте поверх levels/tool_yard.pmap или своей карты. Уже поставленная map
готова, генератор не является обязательным build шагом.

## Software render regression

`original_renders.py` требует native host, Python3 + Pillow + numpy; создаёт два
новых подкаталога внутри нового QA root, рендерит12 пар и сравнивает вне HUD source
badge. `--output` должен быть новым каталогом, старые renders не перезаписываются:

```bash
python3 docs/verification/0.5.0/harness/original_renders.py \
 --host /var/tmp/xbuild/hostbuild/panelka-host --map levels/start.pmap \
 --output /path/to/new-render-qa
```

## Уже построенные ZIP

```bash
python3 docs/verification/0.5.0/harness/verify_packages.py \
 /path/PANELKA-0.5.0.zip /path/PANELKA-0.5.0-Windows10.zip
```

Read-only CRC/SHA/manifest/safe-path/apps/maps/PTX/SDK provenance check, Python3.11+.
Не компилирует/не извлекает SDK, не считает build доказательством hardware execution.
