# Sun / Ambient / static lightmaps — PANELKA 0.7.0

Это освещение существующего C/XSDK/Xenos-движка, не новый PC runtime.
**Sun — бесконечный направленный источник**, а не декоративный диск солнца.
Положение entity — удобная ручка стрелки: поднимать её над всей картой не нужно.
Стрелка показывает **куда идут лучи**, не направление от поверхности к солнцу.

## Быстро проверить отдельно от своих карт

1. Обновить **оба** `release/PanelkaEditor.exe` и `release/panelka.xex` из overlay.
   Старые XEX0.5/0.6 не читают новые PMAP4. Для готовых файлов SDK/WSL не нужны.
2. Открыть `examples/lighting_lab.pmap` через Ctrl+O. Это новая отдельная сцена,
   не замена Workshop/start и не переработанная пользовательская карта.
   Сначала **Ctrl+Shift+S → своя копия под другим именем**.
3. В сцене уже сохранён bake: блок, навес, тонкая стена, ramp и красная лампа.
   В Perspective видны настоящие запечённые тени. `Lighting → Baked preview`
   переключает baked/обычный authoring view, **не** режимы диагностики игры.
4. `Lighting → Add / select Sun` выбирает единственный Sun. Те же действия
   доступны через `Entity + → Sun`. Повторный Add выбирает существующий источник.
5. Справа задать Sun RGB + intensity и отдельно Ambient RGB + intensity.
   **Apply Sun / Ambient** или Enter в поле — одна Undo-операция. RGB — 0…1,
   интенсивности — 0…4, десятичная точка. Ambient — цвет/интенсивность рассеянного
   неба; завышенное значение осветляет тень и снижает контраст.
6. **«Направить / Point At…» → клик по точке карты**. Направление получается
   от ручки Sun к цели и нормализуется. Работает в 3D/ортографических видах;
   в пустом месте используется рабочая плоскость. Esc отменяет выбор цели.
7. **Lighting → Bake static lighting…**. Окно показывает этап и прогресс;
   UI документа заблокирован до завершения. Cancel, Esc и крестик окна bake
   отменяют работу с ожиданием worker. Закрытие главного окна во время bake
   сначала отменяет bake; после завершения редактор можно закрыть обычным образом.
8. После успеха preview автоматически включён, статус **BAKED / CURRENT**.
   **Ctrl+S** сохраняет карту вместе с lightmap; Bake сам не сохраняет файл.
9. **F5** проверяет общую геометрию/лимиты и сообщает состояние освещения.
   **F6** сохраняет авторскую карту и устанавливает PMAP + её обычные assets
   в выбранную папку `levels/` рядом с **реально запускаемым XEX**.
   Отдельного файла lightmap и ручного копирования bake-текстуры нет.
10. Полностью перезапустить title после замены XEX. В игре START → выбрать
    установленный filename → A; Y обновляет каталог. Последующие поддерживаемые
    правки и bake — data-only, без повторной компиляции XEX.

F5/F6 **не запускают игру**. Embedded playtest/F9/gameplay/cart в этот этап не входят.

## Актуальность, Undo и сохранность

- Изменения геометрии, light-facing UV/tint, источников Sun/point light,
  Ambient или metres/luxel помечают **STALE / REBAKE REQUIRED**. Старый bake
  остаётся в памяти/PMAP для Undo, но **не применяется как актуальный**.
- Если bake отсутствует, устарел или не совпадает с emitted mesh этой версии,
  XEX использует **unshadowed Sun + Ambient/point lighting**, без старых теней.
  Несовпадение mesh явно сообщается при загрузке/валидации; нужен новый Bake.
  F6 предупреждает о неактуальном освещении и по умолчанию предлагает Cancel.
- Стрелку Sun можно переместить, не меняя глобального направления: это не
  инвалидирует bake. Имена, spawn, fog и editor Eye/Lock/VisGroups также не
  являются входом освещения. Реальное скрытие геометрии в игре — другое свойство.
- Успешный bake — одна Undo-операция. Отмена/ошибка не заменяет предыдущий bake.
  Undo геометрии/света возвращает старое текущее освещение без пересчёта.
- Save/Save As/F6 сохраняют inline bake, включая явную stale identity. `.bak`
  сохраняется как прежде. Undo не удаляет PTX/sky dependencies.
- Карты без Sun продолжают прежнее vertex lighting. Их не нужно массово
  пересохранять, добавлять Sun или мигрировать. Существующие карты/текстуры/SDK
  overlay не заменяет. Новый пример лежит **в examples/, не в levels/**.

## Что именно запекается

- Отдельный UV lightmap atlas, не усиленная старая face shading. Общие runtime
  triangles используются для box/ramp/convex/displacement и их теней.
- Прямой Sun: четыре visibility samples/luxel, double-sided triangle BVH.
  У point lights также есть статическая проверка видимости.
- Ambient: шесть локальных hemisphere occlusion rays (до 3 м), с ограничением
  затемнения. Это приближённый **ambient/AO, не radiosity и не multi-bounce GI**.
- Непрозрачная статическая геометрия отбрасывает тени независимо от collision
  solid flag. Alpha-details/smoke/FX и специальные raw/glow поверхности не
  превращаются в непрозрачные blockers. Boards/движущийся train получают свет,
  но не отбрасывают постоянные статические тени. Динамических shadow maps нет.
- Интенсивность хранится как RGB8 irradiance/2 и восстанавливается ×2.
  Диапазон bake ограничен 0…2 на канал; большие суммарные intensities насыщаются.
- Фонарик, fog и fixed RGB555/dither остаются runtime-эффектами XEX **после**
  static lighting. Editor показывает тот же atlas, но не эмулирует Xenos,
  game fog/flashlight/retro post-effect или точную display gamma.

## Размер и стоимость

**Lightmap metres/luxel: .125…4**, по умолчанию .5. Меньше число — детальнее
тень, больше rays/память/время. Начинать с .5 или 1; повышать качество после
проверки геометрии. У большого мира слишком мелкий scale может не поместиться:
тогда bake завершится ошибкой с сохранением прежнего результата, не урежет карту.

Один atlas, стороны power-of-two **16…2048**, максимум **16 MiB** GPU pixels;
до60000 quad charts, у каждого 1-luxel gutters. Текстуры материалов по-прежнему
opaque64² PTX, до32 slots; lightmap — отдельная текстура, не расходует map slots.
PMAP1–4 читаются, writer4 для Sun/bake/нестандартных lighting settings,
иначе writer3. PMAP file cap64MiB; строки/числа ограничены и проверяются.
Формат: [MAP_FORMAT.md](MAP_FORMAT.md).

Baker работает в PC worker, XEX только читает/проверяет/загружает готовый atlas.
На Xbox atlas/mesh заменяются после fences; buffer заранее выделен, нет GPU
allocation на каждом переключении карты. Bounded budgets не гарантируют FPS.

## Проверки и границы

Portable core и sanitizer tests проверяют реальные shadows/тонкие blockers,
warped displacement/convex/ramp, сохранение, malformed payload, stale/mesh
mismatch, cancellation и shared-bake Undo. Реальный EXE проверен под Wine/Xvfb;
это **не** native Windows10, не аппаратный Xbox360 и не Xenia acceptance.
XEX собран готовым SDK, не SDK/GCC/FFmpeg rebuild. Пять прежних skipped-rldic
предупреждений остаются; hardware smoke выполняет владелец.

Актуальные результаты/ограничения: [STATUS.md](STATUS.md),
[verification/0.7.0/RESULTS.md](verification/0.7.0/RESULTS.md).
