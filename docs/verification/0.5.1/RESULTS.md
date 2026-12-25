# Verification — PANELKA 0.5.1 hotfix / 2026-12-24

Небольшой **overlay поверх 0.5.0**, не новая полная поставка и не новая карта.
База исходников: Git `6e5f165147611f5423b783ea016ae7742718f0b4`.
Установка: [HOTFIX-0.5.1-RU.txt](../../../HOTFIX-0.5.1-RU.txt).
Текстовые Wine-логи нормализованы в LF без изменения содержания.

## Соответствующие исходникам бинарники

| Файл | Bytes | SHA-256 |
|---|---:|---|
| `release/PanelkaEditor.exe` | 1095559 | `c46e528ea25def02f1cbe36e7dd40fa3491b0034169c5ee1dfd40c28baf4b703` |
| `release/panelka.xex` | 815104 | `b0d11045243f84914e8c7ed1156d4e951686a248c31a574885368838104f6e50` |

C/CMake **0.5.1**, XEX **0.5.1.0**, Title ID `0x50414E4C` не изменён.
Native GCC14.2; MinGW14-posix x64; Wine10 / Xvfb1600×1000 / Mesa25.0.7.
Xbox: готовый GCC15.3/XSDK владельца. SDK/GCC/FFmpeg не пересобирались.

## Исправления и причинная проверка

### Разница между editor и runtime на стыках

У no-explicit-UV PMAP Box runtime применял сетку 1/24 м и разный `grow`,
тогда как editor и Convex рисовали исходные координаты. Теперь у **внешних PMAP**
Box используются авторские bounds. Старый embedded-map render path сохранён.
Полностью закрытая панель может отбрасываться только по **всем настоящим углам**,
без outward probe и уменьшения к центру. Skipped/open shells и невыпуклые
heightfields не используются как доказательство такого перекрытия.

`tests/hotfix_tests.c` проверяет authored bounds, общую off-grid Box/Convex
плоскость/ребро, сохранение открытых border strips и видимой панели внутри
невидимой оболочки. Отдельный синтетический visual fixture воспроизводит щель:
[до](shots/seam-before.png) / [после](shots/seam-after.png). Просмотрено визуально:
в исходном capture в середине стены виден вертикальный зазор, в новом его нет.
Это кадры **host software renderer**, не Xbox/Xenia screenshots.

Та же неизменённая Dust2 снята из двух одинаковых позиций:
[туннели до](shots/dust2-tunnels-entry-before.png) /
[после](shots/dust2-tunnels-entry-after.png),
[T spawn до](shots/dust2-t-spawn-before.png) /
[после](shots/dust2-t-spawn-after.png).
Эти две позиции — визуальный smoke, не доказательство отсутствия любого шва
в каждой точке карты. Команды/позы: [render-captures.txt](render-captures.txt).

Консервативное culling сохраняет больше скрытых полигонов. Загруженные карты
остаются в прежних mesh budgets, но FPS на Xbox/Xenia не измерялся:

| PMAP | Quads в 0.5.1 |
|---|---:|
| original `start` | 57859 |
| Workshop | 836 |
| Feature Yard | 1803 |
| Tool Yard | 1923 |
| отдельный `de_dust2_cs16` | 21797 |

### Выброс в верхних туннелях

Репродукция: feet `(-50,0.004,-50)`, yaw π, затем forward. У пола №334
`lo.y=-2.8`, `hi.y=0.8`; старый `lo+(hi-lo)` возвращал **0.799999952**,
а сохранённая верхняя граница была **0.800000012**. Один ULP превращал контакт
пола в overlap. Горизонтальная коррекция выталкивала к далёкой AABB-границе.
Это **не teleport trigger и не respawn**.
[Трасса до](dust2-trace-before.txt) / [после](dust2-trace-after.txt).

Теперь Box support возвращает `hi.y` точно; endpoints рамп согласованы с bounds;
floor contact имеет tolerance 1e-5 м, а AABB horizontal correction может только
укоротить попытку шага, не переносить на удалённую границу при старом overlap.
Радиус/высота/step игрока, формат PMAP и геометрия самой карты не менялись.

| Точный вход | 0.5.0 max horizontal step | 0.5.1 max horizontal step |
|---|---:|---:|
| 30 Гц | 18.3132629 м | 0.180000305 м |
| 60 Гц | 18.3132629 м | 0.090000153 м |
| 120 Гц | 18.3116570 м | 0.045000076 м |

Новый конец во всех трёх случаях: `(-50,0.800000012,-29.1009979)`, grounded,
**0 deaths**. Логи: [до](dust2-repro-before.txt), [после](dust2-sweep-after.txt),
[Windows/Wine](windows-dust2-repro.txt), [ASan/UBSan](dust2-asan-repro.txt).

На **новой read-only сетке финального PMAP**, не на старой prefinal сетке:
- **6984 supported trajectories, 613233 frames, 0 uncommanded horizontal steps**;
- на той же сетке со старым core: **1768 нарушений**, max22.701м;
- 16 unsupported initial states исключены до движения;
- свободное движение намеренно направлено и с краёв: 485 обычных off-edge
  respawns в новом core /295 в старом, отдельно от collision anomalies.
  Этот sweep **не утверждает**, что все траектории обходят карту без падений.
  Разница общего числа кадров — trajectory останавливается при первом anomaly
  либо respawn; сравнивались одинаковые стартовые положения/направления.

[До](dust2-sweep-before.txt) / [после](dust2-sweep-after.txt).
Старый грубый диагностический порог `abs(dy)>.8` также ловил нормальное свободное
падение, поэтому не является критерием этого результата. Новый harness проверяет
горизонтальное смещение относительно верхней границы интегрируемой скорости и
отдельно учитывает respawn. Исходник: [harness/dust2_check.c](harness/dust2_check.c).

## Регрессии и сборки

| Область | Результат | Evidence |
|---|---|---|
| Новые reduced fixtures против baseline core | **8 PASS /24 FAIL** — ожидаемо | [regressions-before.txt](regressions-before.txt) |
| Те же fixtures после исправлений | **32 PASS /0 FAIL** | [regressions-after.txt](regressions-after.txt) |
| Native build + CTest | **9/9 PASS** | [native-build-tests.txt](native-build-tests.txt) |
| ASan+UBSan+unsigned-char, leaks/halt enabled | **9/9 PASS** | [sanitizer-build-tests.txt](sanitizer-build-tests.txt) |
| Windows MinGW build | PASS | [windows-build.txt](windows-build.txt) |
| Windows/Wine portable suites | **446 checks PASS** | `windows-{hotfix,solid,feature,level,runtime,original,external-original}-tests.txt` |
| Windows/Wine Yard loads + Dust2 editor validation | PASS | `windows-{feature-yard,tool-yard,editor-validate-dust2}-tests.txt` |
| GUI, именно новый release EXE | **50+28 recorded checks PASS** | [phase1](gui-phase1.txt), [phase2](gui-phase2.txt), JSON siblings |
| Embedded original baseline→hotfix images | **12/12 full-frame equality, 0 changed pixels** | [embedded-original-renders.txt](embedded-original-renders.txt) |
| Четыре прежних маршрута Dust2 | PASS, 0 jumps /0 deaths | [existing-map-routes.txt](existing-map-routes.txt) |
| Toolset/exporter/missing-only staging | **17+7+4 PASS** | `toolset-tests.txt`, `session-export-tests.txt`, `staging-tests.txt` |
| Ready XSDK→XEX + structural `check_xex` | PASS | [xbox-build.txt](xbox-build.txt) |

446 = **32+119+133+78+28+28+28**; GUI — отдельный счёт, включающий repeated
Save-exists checks, не 78 независимых hardware tests. GUI проверял настоящие
controls/drags/WIC/Undo/Save-reload/F5 в disposable fixture root, не пользовательскую
карту. Использованы неизменённые [0.5 GUI harness](../0.5.0/harness/README.md)
и новый root `/var/tmp/panelka-051-gui`; получены свежие 0.5.1 логи.

**Исправление прежнего QA-утверждения сохранено:** исторический файл
`T-tunnels-B.route` действительно достигает B, но **обходит верхние туннели**.
Нельзя выдавать его за покрытие этого бага. Текущий tunnel repro и reduced
floor transitions проверяются отдельно, при нескольких частотах и направлениях.

Бывшее сравнение embedded-vs-external original из0.5.0 больше не применяется
как требование pixel equality: authored PMAP rendering намеренно исправлен.
Новое сравнение — **embedded 0.5.0 vs embedded 0.5.1**, без masked areas.

## Сохранность и доставка

- Все20 source/deployed maps+assets совпали с0.5.0 Git baseline; оба shaders
  прежние. 26 protected inputs также совпали с pre-hotfix snapshot:
  [protected-inputs.txt](protected-inputs.txt).
- `de_dust2_cs16.pmap`: **733726 bytes**, SHA256
  `e735d17005948c69f03b9735f4abf2500c19dff3404343bf57eceebcdd79f07a`.
  Не пересоздавался, не переписывался и не включён в patch ZIP.
- Original SDK archive88661873bytes/SHA
  `bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8`
  неизменён.3584 tar entries прочитаны потоково, GCC/glslang/libxsc/libxsdk равны
  установленным после сборки: [sdk-original-match.txt](sdk-original-match.txt).
- Overlay содержит только изменённые code/docs, тесты/evidence и EXE/XEX.
  Нет wrapper folder, `.pmap`, `levels/`, textures, SDK payload, shaders, caches
  или личных settings. Отдельный `HOTFIX-0.5.1.sha256` относится только к patch.
- CRC, manifest и реальное наложение на копию базового0.5.0 ZIP проверяются
  harness `verify_overlay.py`; результат проверки архива находится рядом с ZIP
  во внешнем `PANELKA-0.5.1-hotfix-VERIFY.txt` (без circular checksum в самом ZIP).

## Чего эти проверки не доказывают

**Actual Xbox360, запуск именно этого XEX в Xenia, native Windows10/PS5.1/WSL
first-run и native robocopy здесь не проверялись.** Пять прежних `xenia_scan`
`rldic` skip warnings остаются: plan_area2, xsdk_display_open2, _dtoa_r1.
Software-render seam test и native/Wine physics не являются capture с консоли.
Нет гарантии полного отсутствия любых иных map bugs или заданного FPS.
