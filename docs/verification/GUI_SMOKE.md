> Историческая проверка0.3.0. Текущий этап: [0.4.0/RESULTS.md](0.4.0/RESULTS.md).

# Проверка настоящего Windows GUI — 2026-12-24

Среда: Windows x64 executable, MinGW-w64 GCC 14-posix, Wine 10, Xvfb 1600x1000,
Mesa 25.0.7 OpenGL 4.5 compatibility. Это **не** Windows/Xbox hardware acceptance.
Действия посылались окну XTest-мышью/клавиатурой; проверялись сохранённые файлы
и title saved/dirty, а не только вызовы model API.

- [x] Открытие workshop, видны четыре viewport, Scene, Inspector без обрезания.
- [x] Выделение, nudge с шагом 0.25 м, Ctrl+D/Delete и undo/redo.
- [x] Настоящий native Save As в отдельный временный файл, повторный Ctrl+S,
      замена существующего .bak; источник `levels/*.pmap` не перезаписан.
- [x] Рисование нового блока в Top (40 brushes после копии и рисования).
- [x] Ctrl+A в numeric EDIT, ширина точно 9 м через Inspector + Apply.
- [x] Snapped mouse movement: delta X = 4.25 м, то есть 17 шагов по 0.25.
- [x] E / Scale, drag верхней правой угловой ручки в Top: bounds
      (29.75,0,6)…(38.75,3,13.5) -> (29.75,0,2.25)…(43.75,3,13.5).
      Y не изменился; undo/save восстановили исходные bounds побайтно.
- [x] Level properties через настоящее меню: name/objective/fog/kill Y
      изменены, применены и сохранены; undo/save вернули точный исходный файл.
- [x] Повторное Apply неизменённых level properties не делает документ dirty.
- [x] Native Open (Ctrl+O) заново открыл исходную workshop.pmap.
- [x] RMB + W, непрерывный полёт и relative mouse-look меняют перспективный
      кадр, но не saved revision; MMB pan, wheel, Home также работают.
- [x] F5 проверяет настоящую геометрию движка: 38 brushes,16 entities,816 quads.
- [x] После modal validation viewport перерисовывается без чёрного остатка окна.
- [x] Итоговый временный UI-файл принят host-движком:
      40 brushes,16 entities,872 quads; spawn grounded в (0,0,14).

Скриншоты в `shots/` — реальные захваты/рендер, не нарисованные макеты:
`editor-workshop.png` — финальный exe; `workshop-in-game.png` — software
renderer существующего игрового ядра с новой внешней картой (не фото Xbox).

При повторении на Windows использовать копию карты. Далее пройти hardware
checklist в `docs/STATUS.md`. Не считать неиспробованные сценарии (все сочетания
multiselect, все виды gizmo, все драйверы OpenGL, отказ питания при save и т.д.)
покрытыми этим smoke-тестом.
