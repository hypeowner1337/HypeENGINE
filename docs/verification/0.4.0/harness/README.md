# Session GUI evidence harness

Это сохранённые scripts итоговой Wine-проверки, **не готовый portable CI runner**.
Они управляют настоящим Windows UI, не вызывают внутренние model functions.
22 + 12 assertions — два связанных сценария в одном открытом editor process.

## Предусловия для воспроизведения

- Linux/Xvfb1600×1000 (:99), Wine10 x64 с рабочими WIC/COM/shell dialogs,
  OpenGL compatibility/Mesa, Python3, xdotool и готовый MinGW-w64.
- Свежий **отдельный** fixture root. В записанных scripts `QA` —
  `/var/tmp/panelka-feature-qa/final-verified`. Перед повтором смените эту
  константу в обоих scripts либо используйте новую чистую временную среду.
  **Не удаляйте существующую authoring-папку ради теста.**
- В root положить brick.png, panorama.png, собранный ui.exe; создать
  `map-source/`, `save-as/`, `deployed/`, `blocked/`, `bad-map/`.
- Скопировать `gui-start.pmap` в `map-source/gui.pmap` (только test fixture).
- `ui.c` сохранён из session driver; portability-правки — include
  `commands.h` вместо абсолютного пути и guard повторного UNICODE define. Пример сборки из корня проекта:

```bash
x86_64-w64-mingw32-gcc-posix -municode -static -Ieditor \
 docs/verification/0.4.0/harness/ui.c -o /путь/fixture-root/ui.exe
```

`WINELOADER` должен указывать на работающий wine64; DISPLAY/WINEPREFIX — на ту же
GUI-сессию. Префикс/бинарники Wine, MinGW и Xvfb **не входят** в поставку.

## Начальное UI-состояние

Запустить только один `PanelkaEditor.exe` с fixture `map-source/gui.pmap`.
Выделить в Scene list **Hollow target** (второй brush), вызвать Edit→Make Hollow
(Ctrl+H), оставить numeric prompt открытым. Далее `python3 gui_smoke.py`:
script сам вводит .25 и выполняет весь positive workflow. После PASS, не меняя
выделение/документ, `python3 gui_failures.py` выполняет edge workflow и открывает
F6-installed map. Файлы/история изменяются; сценарии не предназначены для
произвольной пользовательской карты или повторного запуска поверх результата.

UI commands закреплены в editor/commands.h. Filename field в Wine common dialog —
вложенный `Edit`, не ComboBoxEx32 wrapper. Driver ждёт появления окна, даёт .35s
на initialization и использует timeout45s на UI subprocess. Скрипты предполагают
такой же размер окна/canvas для одного pointer drag; иной DPI/layout потребует
проверить координаты.

Ожидаемый финальный fixture:8 brushes/1spawn, displacement17², custom material400,
one sky; shared F5 validation534 quads. Это тест сохранения/инструментов,
не gameplay demo — playable sample находится в levels/feature_yard.pmap.
Итоговые recorded outputs лежат уровнем выше, screenshots — shots/features/.

## Проверка готовых release ZIP

`verify_packages.py` — отдельный read-only verifier поставки0.4.0: CRC, полное
MANIFEST SHA coverage, safe paths, исходные карты/binaries, source/deployed
identity, Feature Yard PTX dependencies и неизменённый SDK payload. Пример:

```bash
python3 docs/verification/0.4.0/harness/verify_packages.py \
 /путь/PANELKA-0.4.0.zip /путь/PANELKA-0.4.0-Windows10.zip
```

Не собирает/не распаковывает SDK. Для `hashlib.file_digest` нужен Python3.11+.
