# PMAP 1/2/3/4 и PTX1 — PANELKA 0.7.0

**0.7.0 читает PMAP1–4. Writer4 для Sun/bake/нестандартных lighting settings,
иначе writer3. PTX1 не менялся.** Старые карты не требуют миграции/Save;
старый XEX0.5/0.6 не читает PMAP4, обновить оба executable один раз.
Texture Tool0.6 сохранил opaque64² PTX,32 map slots и отдельную sky-texture.

## Общие правила

```text
PANELKA_MAP 3
…records…
end
```

- UTF-8, LF/CRLF, optional BOM; пустые строки и `#` comments допустимы.
- Строки в двойных кавычках; escapes `\"`, `\\`, `\n`, `\r`, `\t`.
- Decimal с точкой и optional e/E exponent. NaN/Inf/hex/locale comma запрещены.
- Name до 63 UTF-8 **байт**, objective/hint до 191; IDs 1…2147483646 уникальны
  среди brushes/entities. Array index — не identity.
- Метры, Y вверх, +X восток, +Z юг; yaw в **радианах**, yaw0 смотрит к -Z.
- Неизвестные версия/record, лишние поля, данные после end, missing/duplicate
  references и повреждённые числа отвергаются, не теряются молча.
- `heightrow` следует после своего `displacement`. Проверка существования brush
  и совместимости grid/shape выполняется после чтения всей карты.

## Metadata

Каждый из name/objective/environment/sky не более одного раза:

```text
name "My level"
objective "ДОЙДИ ДО ВЫХОДА"
environment 0.036 -10 0
#           fog   killY legacyObjectives
sky "assets/desert.ptx" 0.5
texture 400 "Sandstone" "assets/stone.ptx"
texture 401 "Ground" "assets/sand.ptx"
```

Defaults: Untitled / EXPLORE THE LEVEL / fog0.036 / killY-10 / legacy0,
без sky/imported textures. Fog 0.005…0.5. Legacy=1 включает прежние HUD objectives
исходного climb-сценария. `sky` и `texture` существуют **в PMAP2/3/4**.
`sky "" 0` означает процедурное туманное небо. Sky yaw -10000…10000 radians;
editor принимает градусы и нормализует поворот.

До 32 texture records с уникальными material ID **400…431**. Name — UTF-8;
path до 191 UTF-8 bytes, безопасный relative путь к **папке PMAP**, например
`assets/brick.ptx`. Запрещены absolute path, `:`, backslash, `..`, `.` components,
пустые components/URL/device paths. `game:/levels/a.pmap` + `assets/x.ptx`
резолвится в `game:/levels/assets/x.ptx`, независимо от рабочего каталога.

Texture/sky metadata не содержит image bytes. Переносить карту нужно вместе
с зависимостями. При отсутствии/неверном размере PTX runtime **отклоняет загрузку**,
а не подставляет старый материал. Metadata и PTX готовятся до world commit.

## Brush

PMAP1 — ровно 24 токена с ключом, обычный box:
```text
brush id "name" x0 y0 z0 x1 y1 z1 kind solid hidden skip fine seed txPX txNX txPY txNY txPZ txNZ r g b
```

PMAP2/3 — те же поля **плюс последний shape** (25 токенов):
```text
brush id "name" x0 y0 z0 x1 y1 z1 kind solid hidden skip fine seed txPX txNX txPY txNY txPZ txNZ r g b shape
```

`min < max` по каждой оси, finite coordinates. Kind: **0 world, 1 boards,
2 moving train +X**. Это не shape. `solid`, `hidden` — 0/1; hidden+solid — collider.
Skip0…255: bits0…5 пропускают рисование +X/-X/+Y/-Y/+Z/-Z, **не** коллизию/picking.
Fine1…4 — lighting tessellation, не displacement power. Seed0…255 хранит рисунок
процедурного фасада. Tint RGB0…16. Materials по каждой из шести граней:
0…127, 200…203, 300…303, а также **зарегистрированные** 400…431.

| Shape | Форма |
|---|---|
| 0 | Box, прежний AABB |
| 1 | Ramp: min.y при min.x, max.y при max.x |
| 2 | Ramp: max.y при min.x, min.y при max.x |
| 3 | Ramp: min.y при min.z, max.y при max.z |
| 4 | Ramp: max.y при min.z, min.y при max.z |
| 5 | Displacement top surface + solid-down volume |
| 6 | Closed convex solid; с PMAP3 (также4), отдельные polygon records |

Shapes1…6 разрешены только у world kind0. Ramp — клин с нижней плоскостью
min.y, пятью ненулевыми гранями и наклонной верхней. Ось без подъёма задаёт ширину.
Для arbitrary rotation/skew в PMAP3 используется baked shape6, не rotation metadata.

```text
brush 2 "Floor" -12 -0.25 -12 12 0 12 0 1 0 0 1 0 32 32 32 32 32 32 1 1 1 0
brush 3 "Ramp uphill -Z" -3 0 -4 3 2 4 0 1 0 0 1 0 32 32 32 32 32 32 1 1 1 4
```

**Make Hollow не новый record.** Editor заменяет box на шесть обычных slabs,
каждый со своим ID, текстурами и коллизией. + толщина внутрь сохраняет внешний
размер, - наружу — внутренний. Результат понятен любому PMAP2 runtime.

## Convex solid, face UV и editor flags (PMAP3/4)

```text
convex brush_id
polypoint brush_id vertex_index x y z
polyface brush_id face_index material vertex_count i0 i1 ...
uv brush_id face_index scaleU scaleV offsetU_px offsetV_px rotation_deg
editor object_id flags
```

Shape6 world brush должен владеть ровно одним convex record; остальные shapes
не должны. `convex` предшествует своим points/faces, vertex/face indices идут
**последовательно с0**. Полигон использует3…64 indices существующих vertices,
обходит контур **против часовой стрелки снаружи** (outward normal по cross product).
Проверяются finite coordinates, planarity, выпуклость каждой face и всего solid,
ненулевой объём, edge pairing обратного направления и использование всех vertices.
Open/inward/self-crossing/interior-point/duplicate/orphan geometry запрещена.
Min/max owning brush должны совпадать с реальными vertex bounds (tolerance0.002m).
Cylinder/Bevel/Rotate/Clip — baked результат, отдельных таких records нет.
`polyface.material` — настоящий материал данной грани; шесть `brush.tex` остаются
валидными fallback metadata, не заменяют polygon material table.

`uv` следует после своего brush, а для convex — после соответствующей polyface.
Не более одного UV record на face. Для box/ramp/heightfield face0…5 — прежние
+X,-X,+Y,-Y,+Z,-Z; для convex — polygon face index. Без записи прежние primitives
используют legacy mapping, convex — world-planar scale1/offset0/rotation0.

ScaleU/V finite, **abs0.03125…1024** (negative=mirror); offsets finite±100000px,
rotation finite±36000degrees. Нулевой scale запрещён. Из surface normal выбирается
детерминированная ортонормальная пара U,V (`geo_uv_axes`); для displacement —
фиксированная normal соответствующей box face, а не меняющаяся shading normal.
Для точки с projected world coordinates a=dot(p,U), b=dot(p,V):

```text
u = (a*cos(angle) - b*sin(angle)) / (3*scaleU) + offsetU/64
v = (a*sin(angle) + b*cos(angle)) / (3*scaleV) + offsetV/64
```

Полученные repeats клипуются в отдельные atlas-safe pieces, а не fract по углам
большого polygon. Это shared editor/runtime C code; fine lighting subdivisions
и procedural tile variants учитываются. Дополнительный bounded work budget на
mapping одного brush —1048576 candidates; actual output ограничен общим mesh
budget, поэтому структурно корректный PMAP всё ещё может быть отклонён runtime/F5.
Fit/World — editor операции, в файл записываются только итоговые числа.

`editor flags`: bit0=**hidden in editor**, bit1=**locked in editor**, значения1…3.
Record следует после существующего brush/entity, максимум один на object;
flags0 опускается. Game parser сохраняет эти flags, но **не использует** их для
render/collision/lights/triggers. Это не `brush.hidden` / `brush.solid`.
VisGroups включены/выключены только в сессии editor и не пишутся в файл.

Примеры новых records и замкнутой topology — `levels/tool_yard.pmap`.
Старые карты не переписываются при Open; только явный Save создаёт PMAP3 (или4 при Sun/bake/custom lighting).

## Displacement records (PMAP2/3)

```text
displacement brush_id power
heightrow brush_id row h0 h1 … hN
```

Power **2/3/4**: Ncells=2^power, Nsamp=Ncells+1 → 5×5, 9×9, 17×17.
Каждый row0…Ncells ровно один раз, в строке Nsamp float высот.
Нужны **все строки**, duplicate/missing/orphan grid запрещены; один grid на brush.
Shape5 должен иметь grid, у других shapes его быть не должно.

- x растёт слева направо от min.x к max.x; row — от min.z к max.z.
- Height **0.000001…1**: worldY = min.y + height·(max.y-min.y).
- Runtime/editor triangulate одинаково: диагональ от (x,z) к (x+1,z+1).
- Collision использует эти triangles и максимум высоты по player footprint,
  не только центр или гладкую shading normal.
- Объём **до min.y** закрыт bottom/skirts; это solid heightfield, не overhang/model.
- В памяти stride17 и 289 slots, но в файле только активные samples.
  Неактивные slots не сериализуются как дополнительные vertices.

Минимальный самостоятельный пример рельефа:
```text
PANELKA_MAP 2
name "Small heightfield"
brush 2 "Floor" -10 -1 -10 10 0 10 0 1 0 0 1 0 36 36 36 36 36 36 1 1 1 0
brush 3 "Mound" -4 -0.5 -4 4 1.5 4 0 1 0 0 1 0 36 36 36 36 36 36 1 1 1 5
displacement 3 2
heightrow 3 0 0.25 0.25 0.25 0.25 0.25
heightrow 3 1 0.25 0.5 0.65 0.5 0.25
heightrow 3 2 0.25 0.65 1 0.65 0.25
heightrow 3 3 0.25 0.5 0.65 0.5 0.25
heightrow 3 4 0.25 0.25 0.25 0.25 0.25
spawn 1 "Player" 0 0 8 0
end
```

Sculpt меняет реальные высоты, при необходимости верх bounds, затем нормализует.
Subdivide — регулярное tensor Catmull-Clark/B-spline refinement высот:
interior even weights [1/8,3/4,1/8], odd [1/2,1/2], по обеим осям. Граница
интерполируется без smoothing; соседние patches автоматически не Sew-ятся.
Smooth применяет interior3×3 и не повышает power. Игра читает **готовый результат**,
сам Subdivide при загрузке не выполняет.

## Прежние entities (одинаковы в PMAP1/2/3/4; Sun отдельно ниже)

```text
spawn      id "name" x y z yaw
checkpoint id "name" x y z yaw
pickup     id "name" x y z item
light      id "name" x y z r g b radius shaft flicker shaftY
waypoint   id "name" x y z leg "hint"
observer   id "name" x y z
goal       id "name" x y z mode
```

Ровно один spawn, всегда checkpoint0. Остальные checkpoint нумеруются порядком
records. Waypoint leg — этот индекс, legs в порядке records не убывают. Пустой
route допустим; marker/hint тогда отсутствуют. Y spawn/checkpoint — **ноги**.
Pickup:1 crowbar,2 extinguisher,3 cart. Light RGB0…16, radius0.1…128,
shaft/flicker0/1. Goal optional и не более одного:1 generic finish,2 прежняя
поездка поезда +X, требующая train geometry kind2. Без goal победа не срабатывает.
Observer сохранён, охота по умолчанию off.

## Legacy detail layer

```text
detail direction [vertex0] [vertex1] [vertex2] [vertex3]
# vertex = x y z  r g b a  u v  nx ny nz
```

50 токенов с ключом: direction6 — arbitrary opaque quad,7 — alpha decal.
RGB до baking, alpha0…1, UV0…1 в atlas, normal-components -8…8. Этот слой
losslessly переносит старые трубы/балки/знаки/декали; в editor пока read-only,
сам по себе не создаёт collision primitive.

## PTX1: байтовый image format

| Offset | Содержимое |
|---|---|
| 0…3 | ASCII `PTX1` |
| 4…5 | width, u16 **little-endian** |
| 6…7 | height, u16 **little-endian** |
| 8… | ровно width·height пикселей **R,G,B,A bytes**, слева направо, верхний ряд первым |

Без compression, native structs, padding или mipmaps. World tile64×64:
**16392 bytes**; sky1024×512: **2097160 bytes**. Размеры/полная длина проверяются,
truncated/лишние bytes запрещены. Runtime переводит RGB в opaque числовые
`0xFFRRGGBB` words независимо от endian CPU; alpha пользовательских images не
используется. Эти words передаются в существующий A8R8G8B8 upload path.

WIC decoder и PC resizer находятся **только в Windows authoring tools**. Xbox читает PTX чистым
C, без PNG/JPEG/Windows dependencies. Original atlas сохраняется; slots400…431 —
64² tiles в reserved region x=256+(slot%12)·64, y=832+(slot/12)·64.
Sky — отдельная texture, opaque/depth-off/unlit pass до мира, wrap U/clamp V.

## Бюджеты и совместимость

4096 brushes,256 entities,12 checkpoints включая spawn,8 pickups,128 lights,
64 waypoints,8 observers,1 goal,24000 legacy details,128 displacement grids,
32 imported materials и одна panorama. **PMAP3:≤512 convex solids,≤192vertices,
≤128faces на solid и≤64vertices на face.** Coordinates ±8192; PMAP до64MiB,
строка<4096 bytes, token<256 bytes.

До meshing проверяются 120000 collision-grid links и консервативный work budget
1048576 tessellation candidates. Затем runtime проверяет **60000 quads**,
**1200 ranges**, **8000 moving train vertices**. Наличие места в этих массивах
не гарантирует FPS больших карт. Каталог — до31 внешнего top-level PMAP + резерв;
filename должен быть короче64 UTF-8 bytes **включая .pmap**. Для Xbox файловой
системы разумно использовать короткие ASCII filenames; display names могут быть UTF-8.

Writer `%.9g` сохраняет binary32. PMAP3 vertices/UV/editor flags и samples
roundtrip точно; CLI Windows/Linux Tool Yard проверяется с PTX dependencies. PowerPC/XEX компиляция выполнена; реальное
Xbox hardware чтение/рендер/контроллер ещё проверяет владелец — STATUS.md.


## PMAP4 — Sun / Ambient / embedded bake

PMAP4 включает все records PMAP3 и новые записи (floats всё так же `%.9g`):

```text
lighting .68 .76 1 .24 .5
#        ambientRGB ambientIntensity metresPerLuxel
sun 3 "Sun" -5 6 5 .4 -.894427191 -.2 1 .93 .78 1
#   id name anchorXYZ travelDirectionXYZ sunRGB sunIntensity
```

Не более одного `lighting` и одного Sun. Sun — обычный stable entity ID,
anchorXYZ в метрах, direction unit length с допуском.001, RGB0…1,
intensities0…4, scale.125…4. Defaults: Ambient(.68,.76,1)/.24, scale.5;
Sun direction(-.4,-.89442719,-.2), RGB(1,.93,.78), intensity1.
Показанная строка Sun — пример другого корректного unit направления.
Sun anchor/name/editor flags не входят в lighting identity; глобальное
направление/цвет/intensity входят. `lighting`/`sun` запрещены в PMAP1–3.

```text
bake 1 0123456789abcdef fedcba9876543210 16 16 1
# algorithm inputIdentity meshTopologyIdentity atlasW atlasH quadCount
chart 0 0 0 4 4
#     sequentialQuadIndex x y width height (including gutter)
lmfill 256 808080
#      count RRGGBB
```

Это схема records, не готовая карта: identities должны соответствовать её
реальным данным. В готовом bake после `bake` — ровно quadCount `chart`, indices
0…N-1 без пропусков/дубликатов, и ровно W×H pixels в row-major порядке.
`lmdata` содержит одну непустую HEX-строку из последовательных RGB triplets
(6символов/pixel); writer выдаёт до40pixels/строку. `lmfill` повторяет один RGB.
Оба типа можно чередовать, вне bake/сверх budget/с неправильным count запрещены.
Альфа восстанавливается FF; pixel — numeric AARRGGBB на CPU, не host byte dump.

Atlas стороны power-of-two16…2048, до60000charts. Ненулевой chart минимум4×4
с1-luxel gutters, внутри atlas, без пересечения с другими charts. Chartless
quad имеет нулевые width/height (не освещаемые special/alpha). Pixels RGB8
кодируют irradiance/2, bilinear sample×2; это **не PTX** и не map material slot.
Algorithm сейчас строго1. Все counts/dimensions/records валидируются до publish;
PMAP cap64MiB, неполный/truncated/duplicate bake отклоняется.

Identities — non-security FNV cache keys, не подпись подлинности файла. Input
покрывает authored geometry/UV/tint, static lights, Sun/Ambient/scale; topology
проверяет counts/static boundary/directions/owners после общего mesher. Не
используются runtime float bits, которые различаются MinGW/PPC. Stale payload
сохраняется для Undo, но runtime не использует его тени. Несовпавший mesh также
отключает atlas и явно требует rebake. `maptool info` проверяет **input/schema**;
actual topology проверяют F5/engine load, не schema-only info.

Память: `Level` владеет immutable shared-refcount `LevelBake`; retain/release в
clone/free/history. GPU lifetime остаётся у Xbox backend, upload after fences.
На Xbox нет offline bake/BVH. Authoring workflow: [LIGHTING.md](LIGHTING.md).
