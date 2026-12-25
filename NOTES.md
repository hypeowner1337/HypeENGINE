# Lighting0.7.0 — актуальная поставка

Sun/Ambient/PointAt → modal bake → editor preview + inline PMAP4 + XEX.
Direct shadows/local AO, не multi-bounce GI; gameplay/cart/PIE отложены.
Новая отдельная examples/lighting_lab.pmap. Исходные maps/assets/готовый SDK
не регенерировались. Обновить Editor и XEX; старые XEX PMAP4 не читают.
Документация: docs/LIGHTING.md, STATUS.md, verification/0.7.0/RESULTS.md.
Host/sanitizers11/11, WindowsWine12commands/591checks, lightingGUI40, CLI29.
Native Windows/Xbox/Xenia/FPS непроверены. Готовые binaries не требуют WSL.

Далее — исторические заметки предыдущих этапов.

> Журнал разработки. Актуальные ограничения и факты — docs/STATUS.md.

# PANELKA — dev notes & handoff

First-person climb through a post-Soviet panel-building mega-structure on
Xbox 360 (Freeboot/RGH), built with xenosworks/xsdk (PR #25, C-only).
Reference images the user supplied are in `refs/`.

## 2026-12-24 / v0.6.0 — standalone texture pipeline / title debug / PS1 colour

Batch Windows EXE with queue/preview/worker/cancel/report; deterministic WIC+PC
resizer, ready PTX byte-copy in editor. PMAP/PTX32-slot budgets unchanged.
XEX default debug, L3+R3 edge, measured submit cadence/CPU scopes/indexed draw
counts, no GPU-time claim. Fixed opaque-world RGB555 + ordered4x4; HUD/raw/FX
preserved, no graphics menu/fog tuning/affine jitter. SDK/maps unchanged.
Host/sanitizer10/10, Wine520, CLI29, converter GUI22, editor PTX GUI16.
Cumulative root overlay0.5.x; current facts/hashes in docs/STATUS.md.

## 2026-12-24 / v0.5.1 — authored render seams / floor-contact hotfix

PMAP no-UV Boxes now render at authored bounds, without legacy snap/grow;
conservative complete-panel culling preserves exposed borders and rejects open
/skipped or heightfield occluders. Embedded legacy render path remains intact.
Box support returns exact maxY; endpoint heights/contact tolerance and bounded
horizontal AABB correction prevent the reproduced18.3m upper-tunnel ejection.
No map/assets/shader/schema/SDK changes. Root-level overlay includes changed
code/docs/tests plus ready EXE/XEX; no wrapper directory or data replacement.
Native9/9, sanitizer9/9, new checks32/32, Windows/Wine446, GUI50+28, original
embedded renders12/12 byte-equal; exact Dust2 entry30/60/120Hz and6984-trajectory
sweep PASS. Natural off-edge falls are counted separately, not hidden.
Logs/hashes/limitations: docs/verification/0.5.1/RESULTS.md. Hardware/Xenia/native
Windows10 execution remains unverified. Map unchanged, no regeneration.

## 2026-12-24 / v0.5.0 — convex tools, face UV, browser, radius Sculpt

Implemented PMAP1/2/3 read / PMAP3 write; shared bounded convex mesh/picking/SAT
collision/contact/footprint support. Real Rotate/Clip/Vertex, Cylinder3–32sides,
all-box-edge Bevel1–4segments, per-face material/UV/Fit/World and atlas-safe repeat
clipping; contextual UI and thumbnail/search/folder WIC browser. Radius Y-only
heightfield Raise/Smooth/Flatten with one Undo; original H-point/Shift-wide and
V-Subdivide retained. Scene Eye/Lock and fixed VisGroups are editor-only.
R is Rotate; Ramp moved to Shift+R. Tool Yard is a NEW map; all existing authored
maps/assets and shaders unchanged. SDK/compiler/FFmpeg not rebuilt.

Added atomic multi-object transform rollback, no-op primitive restoration, stable
displaced UV axes, procedural repeat choice, finite input guards and a real downhill
probe roundoff regression (1681 point samples plus player simulation).
Host8/8, sanitizer8/8, Windows/Wine414 portable checks,78 recorded GUI checks
(including repeated save existence checks),12 original render pairs PASS.
XEX811008/editor1095014bytes; exact hashes/evidence: docs/STATUS.md and
verification/0.5.0. Console/Xenia execution and native Windows10 still unverified.
Historical0.4 evidence/binaries in existing delivery archives are not relabelled.

## 2026-12-24 / v0.4.0 — geometry, assets, map chooser

Four wedge ramps share editor/runtime geometry and collision. Added box Make
Hollow, real heightfield sculpt/Subdivide/Smooth, Windows WIC → console PTX1
textures/panoramic sky, dependency-aware Save As/F6 and paused in-game map chooser.
The original campaign/Workshop and the C/XSDK backend are retained. Feature Yard
is an original playable sample. Source edits to supported maps/assets are data-only
after installing the new XEX once.

Ready owner-provided GCC15.3/XSDK reused unchanged: XEX782336 bytes; editor974635.
Host6/6, sanitizers6/6, Windows/Wine295 portable checks,34 GUI assertions PASS.
See docs/verification/0.4.0/RESULTS.md for exact hashes/logs and limitations.
Actual Xbox hardware, new XEX in Xenia and native Windows10 acceptance are still
unverified. This supersedes, but does not rewrite, the historical entries below.

## 2026-12-24 / v0.3.0 — owner toolchain received; Windows 10 toolset

The owner supplied xsdk-toolchain.tar.zst. It was restored and reused, NOT
rebuilt. GCC 15.3.0 + existing SDK/shader tools compiled panelka.xex successfully
(745472 bytes; check_xex PASS). SDK binary hashes still match the archive.
The earlier "no SDK/XEX" status below is HISTORICAL, superseded by STATUS.md.

Added root SETUP_WINDOWS10 / BUILD_XBOX / START_EDITOR / CHECK_TOOLSET buttons,
WSL host-only setup, pinned checksum + safe prebuilt SDK importer, packaging of
the unchanged original archive and tests. No change to gameplay/platform split.
The project archive can move on Windows: only APP CMake metadata is refreshed,
never the compiler/SDK. Maps in release/ are preserved during builds.

Actual Xbox hardware and native Windows 10 first-run remain unverified. PowerShell
syntax/branches are tested under Linux pwsh with mock wsl.exe, not claimed as a
Windows installation test. Keep the old working console XEX before hardware smoke.

## 2026-12-24 / v0.3.0 — external maps + native Windows editor

Implemented, not just planned. Xbox still C/XSDK; Win32/OpenGL is PC-editor-only.
The complete original map is now `levels/start.pmap` (1881 brushes, 100 entities,
7430 unbaked decoration quads), editable with read-only legacy detail preservation.
`workshop.pmap` is a small independently authored room/corridor demo.

New schema/parser/writer: `level.h/c`; runtime adapter: `level_runtime.c`.
World meshing/baking/grid, original shaders, physics, items/audio/effects preserved.
Bootstrap loads `game:/levels/start.pmap` or relative path, logs error and falls
back to the original builder. Maps without route or train are explicitly safe.

Native Windows x64 editor is compiled in `release/PanelkaEditor.exe`; editor
model/view math is host-testable. Four views, actual box creation/transforms,
room/corridor presets, grid/snapping, properties/entities, 48-step undo/redo,
atomic save/backup, real shared-engine validation. No Xbox OpenGL dependency.

Start continuation with `AGENTS.md` and `docs/STATUS.md`; those supersede the
historical build assumptions below. XSDK archive was NOT supplied: no 0.3.0 XEX
or console run is claimed. PC build tools are separate from XSDK. Native tests,
ASan/UBSan/unsigned-char, Windows executable checks and UI smoke are recorded
in STATUS. Do not automatically rebuild SDK or FFmpeg.

## Status: v0.2.0 — new map, light, hands, effects and HUD (NOT yet run on hardware)

- **Map** rebuilt from scratch in `map.c`: same climb, same shops, readable
  route (signs, painted arrows, lit gates, a marker with the distance). In
  v0.1.3 the way from Magnit to Krasnoe & Beloe was in fact blocked by a tower
  at x=13.70; now it is stairs -> gallery -> arch -> shop yard, on foot.
- **Light** is baked into vertices at start-up: sky, weak sun, 61 lamps with
  shadows, dark corners. The shader only adds the flashlight and the fog.
- **One static mesh** (51k quads) is uploaded once and drawn by ranges; the old
  code rebuilt the world every frame. What moves goes to four small chunks,
  in one of three buffer sets, reused after a fence (v0.1.3 rewrote buffers the
  GPU could still be reading).
- **Blending** is on for decals, effects and the HUD (premultiplied alpha).
- **Hands**: extinguisher OP-5 (gauge needle shows the pressure, hose, horn),
  crowbar, trolley, gloved hands. Drawn at 0.2-0.3 scale within 0.3 m of the
  eye, so they never sink into walls; the HUD is in 1280x720 pixels.
- **Effects** (`fx.c`): jet with splash on surfaces, dust under feet and on
  landing, sparks, splinters, motes, lamp halos and shafts, bags on the wind.
- **HUD** (`hud.c`): same black bars and red lines; larger text, see-through
  crosshair that shows what the item will do (brackets close when the crowbar
  can reach a surface, ring = pressure or trolley speed).
- Winning now takes the player aboard: the train leaves with them.
- Checked here: host self-test 28/28 (walks the whole route by the marker with
  no jumps), ASan/UBSan clean, and the COMPILED Xenos microcode of `panel.frag`
  and `panel.vert` run in xsdk's `xenos-toolchain/xdis/simulate.py` against
  `shade()` of `host_main.c`: 400 random cases, no difference.

## Status: v0.1.3 — textures tile, signs upright, exact culling (NOT yet run on hardware)

- **Texture tiling.** World faces used one quad whose corner UVs went through
  `fract()`, so a facade 16 m wide showed a third of one tile, stretched, and
  no box longer than 3 m ever showed its windows. `mb_box_world` now cuts each
  face into ~3 m tiles, a whole number per edge (`tile_count`), so windows are
  never cut. Heaviest frame found: 11.5k world+HUD vertices (was 6.2k), limit
  72k. `panel.vert`/`panel.frag` are unchanged.
- **Signs/facades were upside down**: v grew upwards while atlas rows grow
  down. `face_uv` now takes v downwards; signs carry art on one face (`sign`).
- **Culling**: the old centre-angle test dropped big boxes whose centre was
  off screen (the train vanished when standing beside it). `view_sees` tests
  the box, then each tile, against the view pyramid and the fog distance;
  back faces are skipped. 40 random views match an unculled render exactly.
- **Z-fighting**: the shader's 1/24 m snap rounded the per-box growth away
  again, so v0.1.2's fix did nothing. Snapping now happens in `game.c` BEFORE
  the growth, `misc.z` stays 0, and `assign_growth` gives overlapping coplanar
  boxes different growth (4 steps, at most 10 mm). Do not turn `misc.z` back on.
- **Pickups** fire once per approach (they re-fired every frame: endless
  tone, frozen viewmodel, and Y could not swap back while standing there).
- **HUD** no longer slides +-10 px while walking: it bobbed, the camera didn't.
- Host renderer clips to the near plane as the GPU does (it used to drop such
  triangles). Self-test: 22 checks.
- `setup_toolchain.sh` builds GCC without host debug info: with it, a 2 GB
  sandbox without swap runs out of memory.

## Status: v0.1.2 — readability pass: HUD, viewmodels, surface-only crowbar, dormant fog/observers

- v0.1.1 confirmed working on hardware by the user. v0.1.2 addresses the
  feedback round: (1) HUD readability -- the red specks inside glyphs were
  the MAGNIT sign's red stripe overflowing its atlas tile (rows 246..263
  vs the 10-row tile) into the first glyph cells; stripe cut to 10 rows.
  Glyphs moved to the strip plane (1.13 m, just in front of the 1.15 m
  strips) with |0.94| margins so edge glyphs no longer clip; strips are
  now dark tints multiplied on dark tiles, pinstripe only on bright tiles.
  Xbox HUD chunk draws with hud_depth (no depth test/write); the host
  renderer mirrors that with a painter's-order gate. (2) Viewmodels:
  crowbar/extinguisher/cart rebuilt at smaller, lower-right proportions
  with swing/spray/push animation. (3) Crowbar rocket is surface-only:
  probe_surface must find a wall/floor/ceiling within 0.24 m pad before
  any impulse; whiffs only animate. (4) Stairs use
  n=ceil(max(run/0.95, rise/0.45)) in both directions; the Krasnoe zigzag
  middle flight moved to a west lane (headroom), supports removed;
  bridge 2 gap widened to a run-jump. Route tests added (S3 climb,
  zigzag waypoints, dormant fog/observers). (5) Fog thickening events and
  observer hunt are DISABLED (GAME_FOG_EVENTS/GAME_OBSERVER_HUNT = 0) --
  code and silhouettes kept for later; game is a calm walker/platformer
  for now. (6) Z-fighting: render-only per-box UV epsilon in the mesher;
  collision untouched.
- Race damage found and repaired this round: duplicated file tails in
  game.c/host_main.c/main_xsdk.c from parallel edits (edit strictly
  sequentially from now on), plus an eaten push-constants block in
  draw_frame restored from the shader contract.

## Status: v0.1.1 — hardware shader-load fix (confirmed on hardware)

- v0.1.0 on the user's console died right after the splash:
  `shader: the vertex layout lacks an input the shader fetches` →
  `panelka: shader load failed: 0xC000000D`, exit 1. Root cause: xsc
  maps GLSL locations to D3D9 usages as 0=POSITION, 1=COLOR,
  2=TEXCOORD0, 3+=TEXCOORD(idx-2) (xenos-toolchain/docs/xsc.md,
  "Interface conventions"). `panel.vert` location 3 (`a_normal`) is
  therefore fetched as TEXCOORD 1 — confirmed by parsing the fetch
  patch records in the built container (usage 5, index 1). The v0.1.0
  host layout supplied `XSDK_USAGE_NORMAL`(3,0) at offset 32, which
  matches no fetch. Fix: `usage=XSDK_USAGE_TEXCOORD, usage_index=1`
  at offset 32 in `main_xsdk.c`; `panel.vert` comment updated. Do NOT
  "correct" this back to NORMAL.
- Same audit found a latent bug: VS/PS float constants are separate
  banks, but only vertex constants were uploaded — `panel.frag`
  fog/flashlight would have read zeroes on hardware. Now uploaded to
  both (`PANEL_VERT_PUSH`/`PANEL_FRAG_PUSH`, struct layout verified
  against both containers' constant tables: mvp@0, fog@4,
  flashPos@5, flashDir@6, misc@7), and `misc.z` (snapping) is restated
  per chunk instead of only when the HUD chunk is reached.

## Status: v0.1.0 — first playable build

- Host loop green: 13/13 logic checks, landmark screenshots in
  `/var/tmp/xbuild/hostbuild/shots/*.png` (regenerate: `bash tools/host/build.sh`).
- Xbox backend `src/main_xsdk.c`: see "Verify on console" below — the user
  runs `release/panelka.xex` and sends back `panelka.log`.
- First `.xex` built 2026-12-23 in a fresh sandbox: toolchain built from
  scratch (C-only PR #25, markers in `/var/tmp/xbuild`, ~35 min wall on
  2 cores), then `panelka.xex` 491520 bytes, XEX2 check PASS. Rebuilds are
  seconds via the fixed `/var/tmp/xbuild/panelka-bld` dir.
- Screenshots of the host renderer are committed in `shots/`.

## Architecture (keep it this simple)

One shared, platform-independent core + two thin backends:

- `src/game.h` — the only API the backends use; says in which order to draw.
- `src/world.h` — internal header of the core; start here.
- `src/atlas.c` — all textures, signs, glyphs, icons: 1024x1024, procedural.
  Alpha = opacity on decals/sprites, "does not glow" on world tiles.
- `src/world.c` — engine half of the world: boxes in a grid, collision queries,
  light baking, the static mesh in 24 m cells, culling, building tools.
- `src/map.c` — what stands where; `route[]` (marker and hints), checkpoints,
  pickups. Decor made of anything but `bx()` has no collision: add `block()`.
- `src/items.c` — item models, hands, their animation.
- `src/fx.c` — particles, jet, halos, shafts. `src/hud.c` — the overlay.
- `src/game.c` — player, rules, events, frame assembly.
- `src/panel.vert/.frag` — one shader for everything; the normal picks the kind
  (raw / observer / decal / light / world). `shade()` in `host_main.c` repeats
  `panel.frag`: change both.
- `src/main_xsdk.c` — xsdk: splash, GPU, present 720p, gamepad, audio, log.
  Pixel centres are on whole coordinates: `hud_matrix` shifts by half a pixel.
- `src/host_main.c` — software renderer of the same `GameFrame`, self-tests,
  `shots`, `shoot`, `walk` (a picture from every waypoint), `atlas`.
  **All gameplay iteration happens here first.**
- `src/font8.h` — generated 8x12 glyphs (`tools/gen_font.py`); it spoils small
  punctuation, so `hand_drawn[]` in `atlas.c` replaces those.

Limits: 4096 boxes, 60000 static quads, 128 lamps, 1200 ranges, 16000 vertices
a chunk; the self-test checks the real map against them.

Budget rule from the brief: few files, no new dependencies, procedural assets
only. Workspace must stay small; the toolchain lives in `/var/tmp/xbuild`.

## Map (x east, z south; heights are what host tests assert)

| # | Place | Feet Y | Way on |
|---|-------|--------|--------|
| 0 | Hall spawn (0, 20) | 0 | north by the lamps, stairs under ВЫХОД, bridge |
| 1 | Magnit terrace (-2, -84.5) | 4.5 | crowbar here; stairs left of the shop, under the red sign |
| 2 | Landing (-2.5, -108.5) | 10.5 | right along the gallery, planks over the gap, arch |
| 3 | Krasnoe & Beloe yard (27, -108) | 10.5 | extinguisher here; iron stairs on the right, shop roof, plank, scaffold |
| 4 | East roof, playground (47, -111) | 32 | gate СВЕТОФОР, broken bridge (no jump needed) |
| 5 | Svetofor plateau (67.5, -105) | 32 | trolley; ram the boards at x 84 (speed > 7) |
| 6 | Platform (90, -111.4) | 34.5 | open train door (104, -114.2) = win |

## Items (hold one; walk over a pickup to swap, Y swaps back)

- Crowbar (ЛОМ): needs a surface within 0.24 m. Floor = hop (up 9.5 + fwd 4),
  wall = bounce (10 away, up 6), ceiling = shove down. Cooldown 0.55 s; a whiff
  only animates.
- Extinguisher (ОГНЕТУШИТЕЛЬ): hold use = jet up (cap +4.6 m/s), pressure
  drains 32/s, regens 48/s after 0.45 s delay.
- Cart (ТЕЛЕЖКА): hold use on ground = target speed 11 m/s; breaks boards.

## Fog & observers

Both are off (`GAME_FOG_EVENTS`, `GAME_OBSERVER_HUNT` in `game.c`). Normal
density 0.036, thick spells 0.42 (~6 m) on a 30-60 s timer. Drawing distance =
4.4/density, so nothing pops in. Observers (5) creep 0.85 m every ~2-3 s only while
unobserved; touch (1.35 m) or staring <9 m for 2.4 s respawns you at the last
checkpoint. Falling below y=-10 also respawns (no death screen).

## Build

```bash
bash tools/preflight.sh      # toolchain markers in /var/tmp/xbuild
bash tools/host/build.sh     # ~5 s: logic self-test + PNG shots (iterate here)
bash tools/build.sh          # 0.2-7 s: release/panelka.xex (only when needed)
python3 tools/check_xex.py release/panelka.xex
```

`/var/tmp` is lost with the sandbox. The built toolchain is packed in
`../toolchain/xsdk-toolchain.tar.zst` (85 MB, `tools/pack_toolchain.sh`);
`tools/build.sh` unpacks it by itself (~4 s) when preflight fails. Checked: a
.xex built from the unpacked copy has the same sha256.

Never re-run `tools/setup_toolchain.sh` if preflight is OK (see
`uploads/xsdk-incremental-build.md`). Known setup pitfall already handled in
the script: a stray texinfo `makeinfo` on PATH breaks the gcc doc stage — the
script installs a fake makeinfo that only creates empty output files.

## Verify on console (next agent: ask the user for this)

1. Copy `release/panelka.xex` to the console (FTP/Aurora), launch, read `panelka.log`.
2. Expected log: display size, `PASS:` lines at exit, fps/pos lines every ~4 s.
3. Things only the console can settle:
   - Right-stick pitch sign (look up = stick up assumed) and yaw direction.
   - Thumbstick axes signs (left stick up = forward assumed).
   - Shader push-constant layout matches (`panel.vert`/`panel.frag` vs the
     generated `panelka_shaders.h` macro names). Verified v0.1.1 against
     both containers' constant tables; still confirm fog/flashlight
     actually appear on screen (they read zeroes until the pixel-constant
     upload was added).
   - Audio thread (`xsdk_thread_create`) and overall frame rate at 720p.
   - v0.2.0: start-up time (`atlas and map built in N ms`; the map is baked on
     the console, a few seconds are expected), `frames a second` and the CPU
     time in the log, blending (glows, smoke, HUD plates see-through), HUD text
     crisp, hands in front of walls.

## Known gaps / next steps (in priority order)

1. A console run of v0.2.0 (see above).
2. No mipmaps: far facades shimmer. Mips need padding in the atlas.
3. Save checkpoint progress to `game:` storage (xsdk save API) — currently
   in-memory only; restart resets the run.
4. Settings (invert Y, sensitivity, flashlight range) — tiny menu on Back held.
5. More anomalies in thick fog: corridor shift while unobserved, distant
   radio chatter. `game_poll_events()` already surfaces everything needed.
6. Low-res render target (640x360 eDRAM + resolve upscale) if 720p is slow.

## Handoff prompt for the next agent

> Work in `panelka/`. Toolchain markers live in `/var/tmp/xbuild` — run
> `bash tools/preflight.sh` first and never rebuild the toolchain if it says
> ok. Iterate with `bash tools/host/build.sh` (logic checks + screenshots,
> ~5 s, no xsdk needed); build the console binary only with
> `bash tools/build.sh` (0.2-7 s, fixed build dir `/var/tmp/xbuild/panelka-bld`).
> Keep the code C17, few files, procedural assets; update this NOTES.md with
> every version bump (also `src/version.h` and `CMakeLists.txt` VERSION).
