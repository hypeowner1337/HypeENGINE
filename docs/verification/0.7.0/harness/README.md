# Reproduce lighting0.7.0 verification

QA drivers, **not release application hooks**. Ready compiler/SDK must already
exist; none of these commands rebuild GCC/XSDK/FFmpeg. Never point output or a GUI
harness at an authored map directory. The new example is read-only input; each
GUI invocation refuses an existing `--work` root and creates disposable copies.

## Portable core / sanitizers

From the project root:

```bash
OUT=/var/tmp/panelka-070-repro/host SHOTS=0 bash tools/host/build.sh
OUT=/var/tmp/panelka-070-repro/asan SHOTS=0 \
  EXTRA_CFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -funsigned-char -fno-pie -no-pie -O1' \
  bash tools/host/build.sh
```

11native CTests. `lighting-tests` is67checks, `presentation-tests`31checks.
`lighting-tests --write-demo NEW_PATH.pmap` is a development-only generator that
**refuses existing output**; do not regenerate the delivered example/maps to run
tests. The ordinary tests construct their own in-memory fixtures/temp files.

## Windows test executables / converter CLI

Cross-build with a ready MinGW-w64 compiler, or use the existing Windows build
launcher. A ready Editor/Texture EXE has no Python/WSL/XSDK runtime requirement.
The following is developer verification on Linux, not the owner's installation:

```bash
WIN_CC=x86_64-w64-mingw32-gcc EDITOR_OUT=/var/tmp/panelka-070-repro/win \
  bash tools/build_editor.sh
# Set WINELOADER to the actual wine/wine64 executable, not a command string.
# Configure an isolated WINEPREFIX with COM/WIC + a functioning display.
export LANG=C.UTF-8 LC_ALL=C.UTF-8
python3 docs/verification/0.7.0/harness/windows_tests.py \
  --build /var/tmp/panelka-070-repro/win --runner "$WINELOADER" \
  --report /var/tmp/panelka-070-repro/wine-tests.txt
python3 docs/verification/0.6.0/harness/texture_cli.py \
  --exe release/PanelkaTexture.exe --runner "$WINELOADER" \
  --work /var/tmp/panelka-070-repro/converter-cli \
  --results /var/tmp/panelka-070-repro/converter-cli.json
```

`windows_tests.py` uses CTest JSON only to enumerate the12registered commands;
it runs each EXE explicitly under Wine. It does **not** claim native-Windows
CTest success. On native Windows omit `--runner` and use an available CTest.
The unchanged0.6CLI harness is reused on the **new** separate Texture EXE;
29checks, not a claim that historical GUI22 was repeated.

Set UTF-8 locale **after** sourcing any local Wine environment script. Cold Wine
services may take time; keep its server alive for a GUI batch. Do not run two
editor/converter GUI suites concurrently in the same desktop/prefix.

## Real editor GUI,40checks

Needs Python3/Pillow, ImageMagick `import`, DejaVuSans.ttf, Wine/OpenGL and Xvfb
(or a working desktop) with at least1600×1000available. Recorded run uses Wine10,
Mesa25.0.7Compatibility and Xvfb:99. Compile the standalone native-control driver:

```bash
QA=/var/tmp/panelka-070-repro
mkdir -p "$QA"
x86_64-w64-mingw32-gcc -O2 -municode -static -Ieditor \
  docs/verification/0.7.0/harness/native_ui.c -lcomctl32 -o "$QA/native-ui.exe"
export DISPLAY=:99 LANG=C.UTF-8 LC_ALL=C.UTF-8
python3 docs/verification/0.7.0/harness/lighting_gui.py \
  --editor "$PWD/release/PanelkaEditor.exe" --ui "$QA/native-ui.exe" \
  --maptool "$QA/host/maptool" --example "$PWD/examples/lighting_lab.pmap" \
  --work "$QA/gui-NEW" --evidence "$QA/evidence"
```

Close all other Editor windows first. The harness starts/stops real EXEs itself,
uses real native controls/menu commands and actual SaveAs/F6 dialogs. It makes
several independent copies: UTF-8authoring, save-copy/install, topology-mismatch,
long cancellation stress and an originallyPMAP3/no-Sun fixture. Long work is
real shadow rays, **no test-only production delay**. If a much faster machine
finishes the stress fixture before automation reaches it, increase only that
synthetic fixture within budgets; never slow down the released app.

Small bakes use a synchronous native command acknowledgement: absence of a
progress window alone can mean "not started yet", not "completed". File dialogs
are allowed to finish initializing controls before the harness enters a path.
Save checks wait for file mtime rather than reading immediately after PostMessage.
Screenshots are automatically labelled **WINE/XVFB, NOT XBOX/NATIVE WINDOWS**.

`maptool info` validates schema/input identity only. Actual emitted-mesh
compatibility is checked separately by the real Editor F5/runtime load; the GUI
suite deliberately tests input-current but mesh-mismatched data with preview off.

## Read-only packaging / actual-baseline overlays

```bash
python3 tests/package_update_tests.py
python3 tools/package_update.py --baseline ../PANELKA-0.5.0.zip \
  --output ../PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip
python3 docs/verification/0.7.0/harness/verify_overlay.py \
  ../PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip ../PANELKA-0.5.0.zip --build \
  --report /var/tmp/panelka-070-repro/overlay-050.txt
# Repeat with the actual immutable previously delivered archives:
python3 docs/verification/0.7.0/harness/verify_overlay.py \
  ../PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip ../PANELKA-0.5.0.zip --build \
  --prior ../PANELKA-0.5.1-hotfix-over-0.5.0.zip \
  --report /var/tmp/panelka-070-repro/overlay-051.txt
python3 docs/verification/0.7.0/harness/verify_overlay.py \
  ../PANELKA-0.7.0-update-over-0.5.x-0.6.x.zip ../PANELKA-0.5.0.zip --build \
  --prior ../PANELKA-0.6.0-update-over-0.5.x.zip \
  --report /var/tmp/panelka-070-repro/overlay-060.txt
```

Packager selects changed/new root-relative files only. **Exactly one explicit new
example** is allowed; all existing `levels/`, arbitrary `.pmap`, `.ptx`, SDK,
settings, caches and private-key types remain excluded. Existing output/foreign
partial files are refused unless the output itself is explicitly overwritten.
No staging/build/network/SDK actions occur during packaging.

Verifier checks safe paths/CRC/complete manifest/three fixed binary pins, applies
to disposable actual baseline copies, asserts all non-overlay files/5user-data
sentinels remain identical and nothing disappears. `--build` does a clean native
build,11CTests and loads the included CURRENT lighting example; never an XEX or
SDK execution. Reports stay outside the project/archive to avoid hash recursion.

## Xbox build (not execution)

`JOBS=2 bash tools/build.sh` uses the supplied ready SDK. The recorded XEX831488B
passes `check_xex`;5skipped-rldic warnings remain. This is not console/Xenia
acceptance. Owner-side smoke starts with the **new separate lighting map**, not
rewriting an old map. No embedded playtest/gameplay/cart feature is implemented.
