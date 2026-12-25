# Verification — PANELKA 0.6.0

Scope: standalone Windows batch texture converter, ready-PTX editor import,
XEX debug overlay and fixed PS1-inspired RGB555/ordered dithering. PMAP/PTX
formats, map/material budgets, authored maps/assets and owner SDK are unchanged.
Cumulative source base: `65b5dcd` (0.5.1); these logs describe the 0.6.0 working
tree, not the historical hotfix binary. No SDK/compiler/FFmpeg rebuild.

## Matching ready binaries

| File | Bytes | SHA256 |
|---|---:|---|
| `release/PanelkaEditor.exe` | 1107825 | `24cddeea2d4c860aa85976c44098ef2561b83ad83067f37391e899c4203ef226` |
| `release/PanelkaTexture.exe` | 700228 | `a484a024fc8aa1bff5ec13f8f9e12fdb9a0e97207d8b040279c42490a35ca0c6` |
| `release/panelka.xex` | 815104 | `3bf15277f30b2acaea3c15e65a74b8ca02294951bee6e419a3f3cbe59f79d65b` |

Version C/CMake0.6.0, XEX0.6.0.0; TitleID remains `0x50414E4C`.
`UPDATE-0.6.0.sha256` in the project root covers each overlay payload file except
the manifest itself. The adjacent delivery `*-update-SHA256.txt` / `*-update-VERIFY.txt`
cover the final ZIP; its digest is deliberately not embedded in itself.

## Executed checks

| Check | Result | Evidence |
|---|---|---|
| Xbox application compile / XEX checker, existing GCC15.3/XSDK | PASS, 815104B; five **pre-existing rldic warnings** | [xbox-build.txt](xbox-build.txt) |
| Both Windows tools, existing MinGW-w64 | PASS; final build staged **0** map/asset files | [windows-build.txt](windows-build.txt) |
| Native CMake/CTest | **10/10**, 2.86s | [host-tests.txt](host-tests.txt) |
| ASan+UBSan, unsigned-char, O1/non-PIE | **10/10**, 7.95s | [sanitizer-tests.txt](sanitizer-tests.txt) |
| Presentation: debug API / real HUD builder / production software shade() | **27/27** | [presentation-tests.txt](presentation-tests.txt) |
| Windows portable executables through Wine10 | **520 checks, 0 failed** | [wine-tests.txt](wine-tests.txt) |
| Fresh WIC/PTX/batch helper after final PC build | **47/47** | [wine-texture-tests.txt](wine-texture-tests.txt) |
| Final converter EXE CLI | **29/29** | [texture-cli.txt](texture-cli.txt), [JSON](texture-cli-results.json) |
| Final converter EXE GUI, native controls under Wine/Xvfb | **22/22** | [texture-gui.txt](texture-gui.txt), [JSON](texture-gui-results.json) |
| Final editor prepared PTX / PNG / F5 / F6 GUI | **16/16** | [editor-ptx.txt](editor-ptx.txt), [JSON](editor-ptx-results.json) |
| Additional software HUD text/geometry fit | **8/8**, synthetic sample fields, not timing | [hud-fit.txt](hud-fit.txt) |
| Missing-only staging / toolset / session exporter | **4/4 +17/17 +7/7** | [tooling-tests.txt](tooling-tests.txt) |
| Root-overlay packager safety regressions | **6/6** | [package-tests.txt](package-tests.txt) |
| Unchanged real Dust2 upper-tunnel repro at30/60/120Hz | **3/3**, grounded,0deaths | [dust2-tunnel-recheck.txt](dust2-tunnel-recheck.txt) |
| Protected source/deployed data + Dust2/SDK snapshot | **24/24 byte-identical** | [preservation.json](preservation.json) |
| Owner archive vs installed compiler/shader/library components | **4/4 identical**,3584 tar entries streamed read-only | [sdk-original-match.txt](sdk-original-match.txt) |

The full Wine520 run preceded the last **converter-layout/repaint-only** rebuild. Fresh
47 helper /29 CLI /22 converter GUI checks followed that rebuild. The editor
binary did not change after its16-check GUI workflow. These are different kinds
of checks, not a combined hardware-frame count. Wine520 breakdown: presentation27,
hotfix32, solid119, features133, textures47, format78, runtime28, embedded28,
external-gameplay28. Historical GUI78/trajectory6984 evidence remains under0.5.1;
it has not been renamed or falsely counted as another0.6.0 run.

### Converter / prepared asset acceptance

- Library>32 files and mixed PNG/JPEG/BMP/TIFF/GIF/Unicode sources, recursive paths.
  Output opaque64² PTX1, exact16392bytes; alpha forced opaque without discarding RGB.
- Decode/resize errors and existing different output do not abort remaining files;
  useful per-file ERROR details, source/no-clobber preservation, identical Reused,
  independent formula-safe UTF-8 CSV reports. Area checkerboard128 vs Nearest tested.
- Real queue selection/preview/modes,1110×720 native-control fit, worker locks,
 44Written+1ERROR,45-row report, second44Reused, clear/recursive/multiselect,
  Cancel with all statuses and no partial PTX; Close safely joins the worker.
- Editor Ctrl+I and browser import exact PTX bytes, Undo/Redo,44-library thumbnails/
  search, second material401, PNG402 matching converter Area; F5 validates and F6
  writes the map plus all3 exact dependencies. Original library remains unchanged.

### Debug / shader acceptance and limitations

Production XEX backend measures successful submitted-frame intervals and CPU
logic/build/submit wall scopes. Counts are actual indexed API calls after slicing,
submitted indices/3 and the resident world mesh, not GPU execution/unique topology.
L3+R3 is an edge, including paused menu handling; Back still quits. Hidden panel
continues collecting samples; no sample means WAITING, never a fabricated FPS.

27 portable checks cover invalid samples/unclamped600ms, toggle/pause/no world
mutation, bounded raw-sentinel HUD geometry,32 RGB555 levels/pattern, unchanged
raw HUD/decal/glow/observer alpha semantics. Shader compiler success + CPU mirror
checks **do not establish Xenos hardware fidelity**.

Additional HUD-fit driver feeds **synthetic** ordinary/slow/large numeric samples
and tests every appended glyph/shadow vertex inside panel `(56,174)-(512,296)` in
the virtual1280×720 HUD. It also checks uint32 counts and99999.99ms CPU fields.
The WAITING and synthetic shots were visually inspected for legibility/text fit.
Target-TV readability, controller chord and real performance still need owner smoke.

## Visual evidence — software/Wine only

- [Texture queue/preview](shots/texture-queue.png), [720px fit](shots/texture-720-fit.png), [per-file error/report](shots/texture-batch-error-report.png): real converter under Wine/Xvfb.
- [Prepared PTX browser](shots/editor-prepared-ptx.png): real editor under Wine/Xvfb.
- [Before0.5.1](shots/ps1-before-SOFTWARE.png) / [after0.6.0](shots/ps1-after-SOFTWARE.png): same read-only Dust2/camera, production software renderer, debug hidden.
- [Debug WAITING](shots/debug-waiting-SOFTWARE.png) / [synthetic text-fit sample](shots/debug-SYNTHETIC-SOFTWARE.png): production HUD, **not a60FPS measurement**.

Style comparison: **740370 changed pixels**, maximum absolute channel difference
**11**, on1280×720 source frames ([JSON](style-comparison.json)); added28px labels
are excluded. The intended first profile is subtle RGB555+4×4 ordered dithering,
not affine UV/vertex jitter or full PS1 emulation. HUD/raw shading is not quantized;
translucent HUD backgrounds can inherit world colour changes behind them.
These numbers are not a quality score, GPU timing or performance result.

## Preservation / overlay

Dust2 —733726B SHA256 `e735d17005948c69f03b9735f4abf2500c19dff3404343bf57eceebcdd79f07a`,
913brushes/12entities,21797world quads. It was not regenerated/resaved; editor
validation and new30/60/120Hz tunnel entry pass without geometry workarounds.
The historical6984-trajectory sweep is not a fresh full-map/no-falls claim.

Source/deployed start/workshop/feature_yard/tool_yard and their assets are identical
to the pre0.6 snapshot. Original ready SDK archive88661873B remains SHA256
`bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8`.
Only application code/shaders were compiled. Archive comparison streamed all3584
entries and compared GCC15.3.0/glslang/libxsc/libxsdk bytes without extraction.

Overlay acceptance is run against the **actual wrapped0.5.0 ZIP**, and separately
against that same base with the delivered0.5.1 hotfix pre-applied. It checks full
manifest/pinned binaries/safe root paths, preservation of every non-overlay file
and four added user-map/texture/settings/SDK sentinels, then a clean native build
and10 CTests in each disposable overlaid tree. Final artifact results/digest are
in the adjacent update-VERIFY file. [Reproduction](harness/README.md).

## Not verified

**Actual Xbox360 / this XEX in Xenia / native Windows10 / native PS5.1 + robocopy +
WSL first-run / real FPS + GPU timing + display scan-out.** Existing scan warnings
are not a proven runtime cause. Owner's stripped Windows optional-feature failure
was not repaired; WSL remains deferred and is unnecessary for ready EXE/XEX use.

Next owner smoke: launch the separate converter on Windows, import ready PTX,
F5/F6; replace the actually launched XEX and restart, verify default debug/L3+R3,
shader/HUD and the unchanged Dust2 tunnel entry. No diagnostic render modes,
inspector, general graphics/fog controls or new entities are part of this update.
