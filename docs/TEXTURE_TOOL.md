# PANELKA Texture Tool 0.6.0

Отдельная Windows x64 программа **`release/PanelkaTexture.exe`**, запуск из корня
через **`START_TEXTURE_TOOL.cmd`**. Это инструмент подготовки библиотеки, не новая
вкладка редактора и не программа для Xbox. Готовый EXE не требует WSL, SDK,
Python, .NET или установки стороннего image runtime; нужны штатные Windows COM/WIC.

## Пакетный рабочий цикл

1. **Input folder → Browse → Queue folder**, либо **Add files…** с multiselect.
   Можно перетащить файлы/папки в окно. Повторно выбранный source не дублируется.
2. **Include subfolders** включает рекурсивный обход; имена подпапок сохраняются
   относительно выбранного input root. Junction/reparse children не обходятся.
3. Выбрать **Output folder**. Допустима новая папка, если есть права её создать.
   Для recursive-пакетов удобнее отдельное дерево вне input, иначе существующие
   выходные PTX тоже являются входными файлами при следующем scan.
4. Выбрать файл в очереди: справа preview **результата 64×64**, увеличенный nearest.
   **Area / smooth** усредняет покрываемые source pixels; **Nearest / pixel art**
   берёт ближайший пиксель. Это детерминированный row-streamed resizer после WIC
   decode, без зависимости от поддержки Fant конкретной реализацией WIC.
5. **Convert queue** обрабатывает весь пакет в worker thread. UI остаётся доступен
   для просмотра результатов/ошибок; изменение очереди/путей/режима заблокировано.
   **Cancel** останавливает после текущего файла. Закрытие окна также ждёт этот
   файл, завершает отчёт и только потом освобождает очередь.
6. В output автоматически появляется уникальный **`conversion-report-*.csv`**.
   **Open CSV report** открывает его штатной программой. CSV — UTF-8 с BOM,
   columns `source,output,status,details,scan_errors,skipped`; последние два —
   накопленные счётчики scan для данной очереди. Текстовые cells экранированы;
   потенциальные spreadsheet formulas предваряются апострофом.

Поддерживаемые входы: **PNG, JPG/JPEG, BMP, TIF/TIFF, GIF, PTX**. Для animated/
multipage берётся первый кадр. Цвет RGB, alpha принудительно opaque. Несquare
image **растягивается до квадрата**, без автоматического crop/letterbox.
World-конвертер не принимает sky PTX1024×512. Небо по-прежнему импортируется
отдельно в editor через Ctrl+Shift+I.

Лимиты: **8192 файла в очереди**, не более32 уровней вложенности и8192 посещённых
папок за scan; source до16384 по стороне и64MP. Непрочитанный/слишком большой/
повреждённый файл получает свой ERROR, остальные продолжают обрабатываться.
Проблемы enumeration/лимиты показываются при scan; предыдущая очередь не удаляется.
Практические ограничения Windows file APIs/прав доступа также действуют.
Окно адаптируется к высоте720px; минимум1110×720.

## Сохранность и конфликты

- Source images не меняются. Разный существующий output **никогда не заменяется**.
- При совпадении всех байтов — **Reused**, без записи поверх существующего файла.
- `wall.png` и `wall.jpg` в одной относительной папке претендуют на `wall.ptx`.
  Первый результат записывается; второй либо Reused, либо явный ERROR. Нет
  скрытого переименования/выбора «победителя». Подпапки помогают разделять имена.
- Новый PTX сначала полностью пишется во временный файл в destination folder,
  затем публикуется no-clobber rename. Ошибка/Cancel не оставляет половину PTX.
- Каждый отчёт получает новое имя. Clear queue очищает только UI/память,
  **не** converted files, старые отчёты или авторские данные.
- При аварийном отключении процесса/питания возможен оставшийся собственный
  `.tmp`; гарантии завершённого отчёта при таком прерывании нет.

## Подключение в редакторе без второй конвертации

Сначала сохранить свою карту. Далее:

- **Ctrl+I → ready `.ptx`**, либо **Materials → Asset Browser → Folder/Open**
  с папкой результатов; выбрать thumbnail → Import / Apply selected.
- PTX проверяется на `PTX1`, точные64×64 и полную длину, затем **копируется
  побайтно**, не пропускается через WIC/resize/re-encode. Валидируется и copied
  snapshot. Новый уникальный `assets/tex….ptx` хранится рядом с PMAP.
- Metadata/назначение материала — одна Undo. Undo **не удаляет файл**: его могут
  использовать предыдущие save/другие карты. Save As/F6 переносят dependencies.
- Browser остаётся nonrecursive и показывает до256 прочитанных files за folder;
  большую библиотеку можно разбить на папки или выбирать файл через Ctrl+I.

**Не путать два ограничения:** библиотека/пакет могут содержать намного больше32
PTX, но конкретная карта по-прежнему имеет **32 custom slots400–431**, opaque64².
PMAP schema/лимит не менялись; нет массовой регистрации всей библиотеки в карте.

PTX1 —8-byte header +64×64×4 RGBA bytes, итого **16392 bytes**. На диске сохраняется
8бит/channel, **RGB555/dithering не запекается в assets**: fixed PS1-inspired
эффект применяется в игровом fragment shader. Preview конвертера и approximate
OpenGL preview редактора не являются эмуляцией Xenos или PS1.

## CLI

```text
PanelkaTexture.exe --batch "D:\images" "D:\ptx"
PanelkaTexture.exe --batch "D:\images" "D:\ptx" --recursive --nearest
PanelkaTexture.exe --convert "D:\images\brick.png" "D:\ptx\brick.ptx" --nearest
PanelkaTexture.exe --help
```

`--convert` требует существующий parent output; `--batch` создаёт output tree.
Без `--nearest` используется Area. Batch всегда пытается записать CSV.
Exit codes: **0** все queued files успешны/reused; **1** file/scan errors;
**2** usage/setup/пустая очередь или ошибка отчёта. При batch ERROR часть хороших
PTX уже может быть готова; это не транзакция всей библиотеки.

Сборка обоих PC tools: `tools/build_editor.sh` либо `editor/build_windows.cmd`.
Тесты/честные ограничения сред — [verification/0.6.0/RESULTS.md](verification/0.6.0/RESULTS.md).
