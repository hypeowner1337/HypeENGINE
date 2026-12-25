# Verification — PANELKA 0.7.0

Lighting-only update, 2026-12-24 session. This records **host/Wine/build**
evidence, **NOT native Windows, Xbox360 or Xenia execution**. No hardware FPS,
GPU-time, display-gamma or controller acceptance is implied. The sandbox clock
in raw test logs differs from the session date; raw timestamps were not rewritten.

## Matching binaries

| File | Bytes | SHA256 |
|---|---:|---|
| `release/PanelkaEditor.exe` | 1160028 | `057350f04c671cfc32241ea14943ef24ea39746934a8904b6a42126586396232` |
| `release/PanelkaTexture.exe` | 925391 | `35702d9de1691323c38478df92e056522757936d1dcc284225cec7ca0c5cd3fc` |
| `release/panelka.xex` | 831488 | `9fe5113fcce712ab7daeec5d9b1925ede4e6599594d6de0cde9c0b0b5858bc47` |

C/CMake0.7.0, XEX0.7.0.0, TitleID0x50414E4C. Previous0.6 hashes/QA remain
historical and must not be applied to these files. Shader and runtime consumer
are compiled into this XEX; the PC offline baker/BVH is not.

## Core, regression and build results

| Evidence | Result |
|---|---|
| [host-fifth.txt](host-fifth.txt), [host-ctest.txt](host-ctest.txt) | **11/11 CTests** |
| [asan-second.txt](asan-second.txt), [sanitizer-ctest.txt](sanitizer-ctest.txt) | **11/11 ASan+UBSan+unsigned-char** |
| [windows-fifth.txt](windows-fifth.txt) | Ready MinGW build, Editor/Texture/tests, **PASS**,0existing assets replaced |
| [wine-tests.txt](wine-tests.txt) | **12/12 explicit Windows test commands**, **591 passed/0failed** |
| [lighting-gui.json](lighting-gui.json) | Real Editor EXE, Wine/Xvfb, **40/40** |
| [converter-cli.json](converter-cli.json), [converter-cli.txt](converter-cli.txt) | Current separate Texture EXE, **29/29 CLI** |
| [staging-tests.txt](staging-tests.txt) | **4/4** missing-only staging regressions |
| [toolset-tests.txt](toolset-tests.txt) | **17/17**, pwsh/Linux harness, not PS5.1/WSL first run |
| [session-export-tests.txt](session-export-tests.txt) | **7/7**, same limitation |
| [package-tests.txt](package-tests.txt) | **7/7** disposable overlay packager regressions |
| [xbox-third.txt](xbox-third.txt) | **XEX build/check PASS**, ready owner SDK reused |
| [preservation.txt](preservation.txt) | **26/26 pre-lighting protected files unchanged**, plus original external Dust2 SHA check |

Windows check breakdown: lighting67, presentation31, texture47, hotfix32,
solid119, feature133, format78, runtime28, existing gameplay regressions28+28.
Two additional yard-inspection commands also pass. This is explicit Wine
execution, **not native Windows CTest** or a new gameplay/playtest feature.
Historical converterGUI22/editorPTXGUI16 in verification/0.6.0 were not relabelled
or added to the fresh0.7 count.

### Lighting-specific coverage

`tests/lighting_tests.c` runs the real shared mesher/baker. Measured4cm opaque
slab: red irradiance **shadow .10980 / exposed1.01961**. Includes overhang,
thin directional blocker, ramp, convex cylinder, warped suspended displacement,
shadowed point light, moving caster exclusions, chart gutters, deterministic
repeat, embedded PMAP4 roundtrip/currentness, stale/runtime fallback, topology
mismatch rejection, cancellation in four phases with old bake retained,
shared-refcount Undo/Redo, Sun uniqueness/groups, limits and18malformed fixtures.

`presentation-tests.c` now has31checks: prior real HUD/retro/alpha semantics,
separate bilinear irradiance multiplication, raw/HUD ignoring light UV,
flashlight still lighting a black baked shadow and56B/lightUVoffset48 agreement.
These exercise the **production CPU shader mirror**, not a GPU renderer.

### Real editor GUI coverage

The harness drives native Win32 controls of the released Editor EXE. It does
not bypass commands or inject baked pixels. Uses only disposable UTF-8-path
copies of the new independent example and synthetic stress scenes.

- Linux-authored current bake displayed by the Windows EXE; all14Sun controls
  fit a1120×720window. Unchanged compact fields preserve exact values/current bake.
- Sun anchor-only edit stays current/undoable. Edited Sun colour/intensity and
  Ambient persist, mark stale and restore correctly with Undo/Redo.
- Production worker makes a new bake; bake Undo/Redo shares the previous/new
  immutable payload. Baked/ordinary-authoring canvas pixels genuinely differ.
- Point At clicks the map, produces a unit travel direction, supports one Undo
  and Escape cancellation. Add/select Sun never duplicates the entity.
- F5 validates shared geometry + current state. Actual Save As/F6 common dialogs
  save/install identical inline pixels without an extra lightmap dependency.
- Reopening the installed PMAP retains edited Sun/bake. Actual geometry nudge
  invalidates it, one Undo restores currentness.
- Deliberate mesh-signature mismatch is rejected/reported by F5 **even when
  preview is off**; F6 warns before installing unshadowed fallback. Rebake repairs it.
- During real long shadow work, document stays disabled, queued Delete cannot
  mutate it, progress remains queryable. Cancel button, progress-window close
  and main-window close each join the worker and preserve the old bake/entities.
- First Sun on a separate PMAP3 fixture upgrades only that saved fixture to4;
  its first successful bake becomes current. All editor processes exit normally.
- The source `examples/lighting_lab.pmap` stays byte-identical throughout.

App logs: [editor-main.txt](editor-main.txt), [editor-reopened.txt](editor-reopened.txt),
[editor-topology.txt](editor-topology.txt), [editor-cancel.txt](editor-cancel.txt),
[editor-add-sun.txt](editor-add-sun.txt). Control positions: [sun-720-controls.txt](sun-720-controls.txt).

### Visually inspected captures

All files have a visible **WINE / XVFB / NOT XBOX / NOT NATIVE WINDOWS** banner:

- [Sun / current saved bake / compact panel](shots/editor-sun-baked-720.png)
- [Edited lighting / stale](shots/editor-sun-stale-720.png)
- [Rebaked Sun + point-light shadows](shots/editor-sun-rebaked-720.png)
- [Ordinary authoring shading, preview off](shots/editor-unbaked-authoring-720.png)
- [Real bake progress and Cancel](shots/editor-bake-progress.png)

Editor GL1.1 multipass uses the saved atlas, not Xenos/game fog/flashlight/retro
post-fx. These images do not establish final console colours or performance.

## Preservation and target limitations

No existing maps/assets were regenerated, replaced, migrated or deleted.
No Dust2 runtime/playtest in this task; its separately supplied original was
checked by read-only SHA only. Build staging added **0files**. Ready owner SDK
archive and installed GCC/glslang/libxsc/libxsdk match the pre-lighting snapshot;
SDK/GCC/FFmpeg were **NOT rebuilt**. Delivered0.6ZIP also remains byte-identical.

Five `xenia_scan` skipped-rldic warnings remain: plan_area×2,
xsdk_display_open×2, _dtoa_r×1. Xenia results through those functions are
unreliable. Compilation/check_xex does not prove a successful console/emulator
launch. Native Windows10, Xenos sampling/output, real map-switch memory/FPS,
TV readability, controller and PS5.1/WSL first run remain owner-side checks.

This is direct Sun/point occlusion + local ambient/AO, **not multi-bounce GI**.
No dynamic shadow maps, gameplay/cart changes or embedded Play-in-Editor.

## Reproduction and packaging

See [harness/README.md](harness/README.md). Earlier in-progress checks caught and
corrected compact-number rounding, input-only current labels and the WM_PAINT
mesher exclusion. One early Wine automation run faulted inside a common dialog;
final harness waits for its complete controls before entering a path. Fast bake
completion is synchronized, not inferred from a progress window that may not yet
exist. The final reported run is40/40; none of those earlier attempts is counted
as acceptance or native-Windows evidence.

The root overlay verifier checks CRC/safe paths/full SHA manifest/binary pins,
applies to disposable copies of actual0.5.0,0.5.0+delivered0.5.1 and
0.5.0+delivered0.6.0, preserves existing maps/assets/settings/SDK and five user-data
sentinels, and optionally builds/runs11CTests + loads the self-contained current
lighting example. It never executes XEX, extracts SDK or edits the real project.
Final archive-specific reports/SHA live beside the delivered ZIP (avoids a
self-referential archive hash inside the archive).
