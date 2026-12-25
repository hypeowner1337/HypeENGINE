# Reproduction — PANELKA 0.6.0

These are QA-only drivers, **not application test hooks**. Source maps/assets and
SDK are read-only. Use fresh temporary work directories, never the authored map
folder as a test output. Portable C tests are in `tests/`; CMake registers 10
native tests / 11 Windows tests. See `docs/BUILD.md` from the project root.

The recorded GUI runs use real Win32 EXEs/controls under **Wine10 + Xvfb**, not
native Windows or an Xbox/Xenia capture. Pillow, Python3, DejaVuSans.ttf, ImageMagick `import`
and existing MinGW are needed for the GUI harness. Wine must have COM/WIC and a
working display. Use an isolated prefix configured by your environment.

## CLI — 29 checks

The CLI driver creates its own disposable mixed-codec/Unicode/corrupt/conflict
fixtures and checks bytes/reports/exit codes. Native Windows may omit `--runner`.
On Linux set `WINELOADER` to the real wine/wine64 executable, not a shell command.

```bash
export LANG=C.UTF-8 LC_ALL=C.UTF-8
QA=/var/tmp/panelka-060-repro       # choose a NEW directory for this run
mkdir -p "$QA"
python3 docs/verification/0.6.0/harness/texture_cli.py \
  --exe release/PanelkaTexture.exe --runner "$WINELOADER" \
  --work "$QA/cli" --results "$QA/cli.json"
```

A non-UTF-8 locale in Wine can make Cyrillic `_wfopen` fail with Win32 error2;
set the locale **after** sourcing your local Wine environment.

## Converter GUI — 22 checks

Compile both standalone control drivers with the **current** `commands.h`:

```bash
CC=x86_64-w64-mingw32-gcc
"$CC" -O2 -Ieditor -municode -static \
  docs/verification/0.6.0/harness/native_ui.c -lcomctl32 -o "$QA/native-ui.exe"
"$CC" -O2 -Ieditor -municode -static \
  docs/verification/0.5.0/harness/ui05.c -lcomctl32 -o "$QA/ui05.exe"
python3 docs/verification/0.6.0/harness/prepare_fixtures.py --work "$QA/fixtures"
```

`prepare_fixtures.py` refuses an existing destination. It generates 44 brick PNGs,
one bad PNG, one nested image, 24 slow cancellation inputs and a tiny independent
editor map. It never copies or regenerates Dust2 or any project map. In a fresh
Wine desktop at **DISPLAY=:99, 1600×1000** start `release/PanelkaTexture.exe`,
wait until the window appears, then run (do not run both GUI suites concurrently):

```bash
export DISPLAY=:99
python3 docs/verification/0.6.0/harness/texture_gui.py \
  --ui "$QA/native-ui.exe" --work "$QA/fixtures/gui" \
  --results "$QA/converter-gui.json" --shots "$QA/shots"
```

The harness manipulates folder/multiselect controls, tests 1110×720 window fit,
uses the production worker and closes the application during the last batch.
Worker-locking assertions use the deliberately slow inputs; the44 small tiles
can legitimately finish before two cross-process control queries complete.
Cancellation is checked at a file boundary, not inside WIC decode. If a very fast
machine completes all 24 images before the automation reaches Cancel, increase
fixture dimensions within the 64MP/16384-side input limits and rerun in a fresh
work directory. That timing-sensitive failure is not itself proof of data loss.

## Editor prepared PTX — 16 checks

The successful GUI run above leaves 44 valid PTX files in
`$QA/fixtures/gui/gui-verified-output`. Close all other editor windows. Start
`release/PanelkaEditor.exe` with the Windows path of
`$QA/fixtures/editor/qa.pmap` as its sole argument. In Wine a Unix absolute path
`/var/tmp/...` maps to `Z:\var\tmp\...` (`winepath -w` can translate it).
Wait for the editor, then:

```bash
python3 docs/verification/0.6.0/harness/editor_ptx_gui.py \
  --ui "$QA/native-ui.exe" --ui05 "$QA/ui05.exe" \
  --map "$QA/fixtures/editor/qa.pmap" \
  --library "$QA/fixtures/gui/gui-verified-output" \
  --png "$QA/fixtures/gui/input/03_brick.png" \
  --results "$QA/editor-gui.json" --shots "$QA/shots"
```

This changes **only the generated map**, imports actual library PTX, checks exact
copies, Undo/Redo, thumbnail search, a normal PNG, F5 and real F6 dialogs plus all
installed dependencies. The old ui05 *source* is reused as a control driver,
not as a claim that historical GUI78 was rerun. Save checks wait for mtime;
reading the map immediately after `PostMessage` creates false failures.

## Software style comparison / HUD text fit

`render_probe.c` includes production `host_main.c` to use its `shade()`. It hides
the debug panel and sets only a read-only transient player pose for comparison.
The baseline in the recorded run was commit `65b5dcd` (0.5.1 core + host source),
not the 0.5.0 ZIP. `HOST_SOURCE` / `OLD_CORE` permit that separate baseline build;
do not overwrite the current source tree to obtain it.

```bash
gcc -std=gnu17 -O2 -Isrc docs/verification/0.6.0/harness/render_probe.c \
  /var/tmp/xbuild/hostbuild/libpanelka_core.a -lm -o "$QA/render-new"
"$QA/render-new" /path/to/separately-delivered/de_dust2_cs16.pmap "$QA/style.ppm"
gcc -std=gnu17 -O2 -Isrc docs/verification/0.6.0/harness/hud_fit.c \
  /var/tmp/xbuild/hostbuild/libpanelka_core.a -lm -o "$QA/hud-fit"
"$QA/hud-fit" /path/to/de_dust2_cs16.pmap "$QA/debug"
```

`hud_fit.c` checks actual appended HUD vertices/glyph shadows against the panel
in a virtual1280×720 layout: WAITING, ordinary, slow and large-field synthetic
samples, 8 checks. Its displayed60FPS is **explicitly synthetic fit data**, not
an engine measurement. The game backend never uses those test constants.

All delivered PNGs have visible software/Wine labels; the synthetic HUD shot is
additionally marked NOT FPS MEASUREMENT. Raw PPM outputs have no label. Label
and convert them before sharing, so they are not confused with console evidence.
The colour difference numbers exclude the added banner; translucent HUD
background pixels can inherit the changed world colour underneath.

## Root overlay verification

Unlike full-project `tools/package.py`, `tools/package_update.py` selects only
changed/new code/docs/tests/launchers and the three ready binaries relative to
the original light0.5.0 ZIP. It does not compile, stage maps, unpack SDK or delete
user files. Existing output/partial is refused unless output overwrite is explicit.
The internal SHA manifest excludes itself. Example from the project root:

```bash
python3 tools/package_update.py --baseline ../PANELKA-0.5.0.zip \
  --output ../PANELKA-0.6.0-update-over-0.5.x.zip
python3 docs/verification/0.6.0/harness/verify_overlay.py \
  ../PANELKA-0.6.0-update-over-0.5.x.zip ../PANELKA-0.5.0.zip \
  --build --report /path/to/overlay-050.txt
python3 docs/verification/0.6.0/harness/verify_overlay.py \
  ../PANELKA-0.6.0-update-over-0.5.x.zip ../PANELKA-0.5.0.zip \
  --prior ../PANELKA-0.5.1-hotfix-over-0.5.0.zip \
  --build --report /path/to/overlay-051.txt
```

Verifier checks CRC/safe root-relative entries/full manifest/pinned binaries,
extracts the actual base into a **new disposable directory**, optionally applies
the delivered0.5.1 first, adds four user-data/settings/SDK sentinels, then applies
the update. Every untouched file must stay byte-identical, with no removed files.
`--build` performs only a clean native application CMake build and 10 CTests in
that disposable tree; it never executes an EXE/XEX or any SDK build.
Reports containing the final ZIP digest are stored **outside** the ZIP to avoid
a self-referential artifact hash. The adjacent update-VERIFY/SHA256 files are
final artifact evidence; historical hotfix0.5.1 manifests do not validate0.6.0.
