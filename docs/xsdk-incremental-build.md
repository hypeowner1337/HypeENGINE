---
name: xsdk-incremental-build
description: Как обновлять приложение на xsdk (yt360) за секунды и никогда не пересобирать кросс-тулчейн и FFmpeg заново. Короткий операционный скилл для ИИ-агентов: что уже собрано, как это проверить, что кэш ломает и в каком порядке выпускать релиз.
version: 1.0
updated: 2026-12-22
applies_to: Xbox 360 homebrew на xenosworks/xsdk (C-only, PR #25) + FFmpeg 7.1.5; проект-пример — /home/user/yt360
---

# Быстрые сборки xsdk без пересборки тулчейна

Цель скилла: агент, начав новый чат, **не тратит 40 минут** на `setup_toolchain.sh`, а за 0,2–7 с получает свежий
`yt360.xex`. Всё, что для этого нужно, — знать, *где* лежит кэш и *чем* он помечен.

> **Главное правило.** Тулчейн (`xsdk-gcc`), `libxsdk.a` и `ffmpeg-xsdk` собираются **один раз на песочницу**. Любая
> правка `src/` — это только компиляция приложения. Если ты собираешься запустить `tools/setup_toolchain.sh` или
> `tools/build_ffmpeg.sh` «на всякий случай» — **не надо**, сначала `bash tools/preflight.sh`.

---

## 1. Две петли разработки

| Петля | Команда | Время | Что проверяет | Нужен ли xsdk |
|---|---|---|---|---|
| **Логика и UI** | `bash tools/host/build.sh` → `/var/tmp/xbuild/hostbuild/uisim` и `core_test` | ~12 с | интерфейс, поиск, API, субтитры, главы, плеер — та же логика, картинка/звук через SDL-заглушку | **нет**, только хостовый gcc + `ffmpeg-host` |
| **Консоль** | `bash tools/build.sh` → `release/yt360.xex` | 0,2–7 с | настоящий PowerPC-бинарник, big-endian, VMX128 | да, но уже собран |

Практика: 95 % итераций — хост-петля (снимки `uisim`, ASan, `core_test`). XEX собирается перед выпуском версии и когда
правка касается платформенного кода (`src/*_xsdk.c`, `src/import_xam.S`, `CMakeLists.txt`).

---

## 2. Маркеры кэша (что чем считается собранным)

Всё лежит в `ROOT=${ROOT:-/var/tmp/xbuild}` — **вне** рабочей области, чтобы не занимать снапшот (~128 МБ).

| Путь | Что это | Пересборка стоит |
|---|---|---|
| `xsdk-gcc/bin/powerpc-xsdk-elf-gcc` | кросс-компилятор + newlib (173 МБ) | **~35 мин** (C-only, без C++) |
| `work/build/gcc.done` | маркер «тулчейн собран», его проверяет `setup_toolchain.sh` | — |
| `xsdk/build/libxsdk.a` | сама библиотека SDK (129 МБ с исходниками) | входит в те же 35 мин |
| `xsdk-gcc/bin/glslang` | компилятор шейдеров `glslang-xenon` | ~2 мин |
| `ffmpeg-xsdk/lib/libavcodec.a` | статические FFmpeg под PowerPC (6,6 МБ) | **~3 мин** |
| `ffmpeg-host/lib/libavcodec.a` | FFmpeg под Linux для `uisim`/`core_test` (28 МБ) | ~3 мин |
| `yt360-bld/` | CMake-кэш и объектники приложения (15 МБ) | 7 с, если удалить |
| `hostbuild/`, `hostasan/` | собранные хост-бинарники | 12 с каждый |

Проверка одной командой — `bash tools/preflight.sh`: печатает ok/нет по каждому маркеру, версию gcc, совпадение версии в
`src/version.h` и `CMakeLists.txt`, занятое место и итоговую подсказку. Возвращает 1, если чего-то не хватает.

---

## 3. Единственный правильный способ собрать XEX

```bash
bash tools/build.sh          # сам решит, что можно пропустить
```

Что он делает по шагам (и почему это безопасно запускать сколько угодно раз):

```bash
# 1) тулчейн — только если маркеров нет
[ -x $ROOT/xsdk-gcc/bin/powerpc-xsdk-elf-gcc ] && [ -f $ROOT/xsdk/build/libxsdk.a ] || bash tools/setup_toolchain.sh
# 2) FFmpeg под PowerPC — только если нет библиотеки
[ -f $ROOT/ffmpeg-xsdk/lib/libavcodec.a ] || bash tools/build_ffmpeg.sh
# 3) патч флага INSECURE_SOCKETS — идемпотентно (grep перед git apply)
grep -q -- '--system-flags' $ROOT/xsdk/tools/elf2xex.py || git -C $ROOT/xsdk apply third_party/xsdk/xsdk-system-flags.patch
# 4) приложение: CMake сам решает, что перекомпилировать
cmake -S . -B $ROOT/yt360-bld -DCMAKE_TOOLCHAIN_FILE=$ROOT/xsdk/cmake/xsdk.cmake -DXSDK_TOOLCHAIN=$ROOT/xsdk-gcc …
cmake --build $ROOT/yt360-bld -j$(nproc)
```

Замеры на 2 CPU (2026-12-22): ничего не изменилось — **0,18 с**; `touch src/app.c` — **3,4 с**; `rm -rf yt360-bld`
и с нуля — **7,4 с**. Пересборка из тех же исходников даёт **тот же sha256** XEX (сборка воспроизводимая).

---

## 4. Что ломает кэш, а что нет

| Действие | Нужна пересборка тулчейна? |
|---|---|
| правка любого файла в `src/`, `third_party/cjson`, `assets/`, `shaders/` | нет — 0,2–7 с |
| смена версии в `src/version.h` и `CMakeLists.txt` | нет |
| удаление `yt360-bld/` | нет — 7 с |
| `rm -rf /var/tmp/xbuild/yt360-bld` в целях «чистой сборки» | нет, это нормальный приём перед релизом |
| смена ветки/коммита `xsdk` (например `pr25` → `main`) | **да**, тулчейн и `libxsdk.a` |
| правка `CMakeLists.txt` в части toolchain-переменных (`-mcpu`, `-mcall-xsdk`) | **да** |
| пересборка FFmpeg с другим набором кодеков/патчей | только `build_ffmpeg.sh` (~3 мин), тулчейн не трогать |
| новая песочница / очистился `/var/tmp` | **да** (единственный честный случай) |

---

## 5. Запреты (на них чаще всего теряют время)

1. **Не запускать `tools/setup_toolchain.sh` и `tools/build_ffmpeg.sh` «профилактически»** — 35 и 3 минуты впустую.
2. **Не удалять `/var/tmp/xbuild`** ради места: он и так вне снапшота. Чистить можно только `yt360-bld`, `hostbuild`,
   `hostasan`, `work/src` (архивы), `.bak`.
3. **Не пересобирать тулчейн ради одной импортируемой функции** (например `XamResetInactivity`): объявляй импорт
   внутри приложения (`src/import_xam.S`), а не патчь xsdk.
4. **Не менять `ROOT`** между сборками: объектники и маркеры привязаны к пути.
5. **Не вызывать `cmake --fresh` / не создавать второй каталог сборки** — потеряешь 7 с и получишь два XEX, из которых
   непонятно какой свежий.
6. **Не копировать `xsdk-gcc` внутрь проекта**: 173 МБ в снапшоте = обрезанный снапшот.
7. **Не верить, что «сборка прошла» = «работает на консоли»**: флаг `INSECURE_SOCKETS` проверяется отдельно —
   `python3 tools/check_xex.py release/yt360.xex` (ожидается «флаги 0x61»).

---

## 6. Релиз за 30 секунд

```bash
bash tools/preflight.sh                     # 0,1 с: всё ли на месте, версии совпадают
# правим версию В ДВУХ местах: src/version.h ("0.4.5") и CMakeLists.txt (VERSION 0.4.5.0)
bash tools/build.sh                         # 3–7 с
python3 tools/check_xex.py release/yt360.xex   # ожидается: системные флаги 0x61, INSECURE_SOCKETS есть
python3 /tmp/mkzips.py                      # zips: yt360-<ver>.zip, yt360-<ver>-src.zip (в нём поднять ver и glob старых)
```

Документация обязательна в том же заходе: `README.md` (статус + таблица управления), `NOTES.md` (запись
«<версия>: <тема>»), при новых сторонних фактах — `THIRD_PARTY_NOTICES.md`.

---

## 7. Если кэша нет (единственный случай полной сборки)

```bash
bash tools/preflight.sh          # покажет, чего именно нет
bash tools/build.sh              # сам вызовет setup_toolchain.sh (~35 мин) и build_ffmpeg.sh (~3 мин)
```

Пока идёт тулчейн, полезно **не сидеть без дела**: всё, что проверяется на хосте (UI, парсинг, сценарии `uisim`),
делается без xsdk — `bash tools/host/build.sh` (нужен только `ffmpeg-host`, ~3 мин).

---

## 8. Готовый промпт для другой нейросети

> В проекте уже собран кросс-тулчейн xsdk и FFmpeg: маркеры — `/var/tmp/xbuild/xsdk-gcc/bin/powerpc-xsdk-elf-gcc`,
> `/var/tmp/xbuild/xsdk/build/libxsdk.a`, `/var/tmp/xbuild/ffmpeg-xsdk/lib/libavcodec.a`. **Не пересобирай тулчейн и
> FFmpeg.** Сначала запусти `bash tools/preflight.sh`. Для итераций по интерфейсу и логике используй
> `bash tools/host/build.sh` (~12 с) и `uisim`; XEX собирай только через `bash tools/build.sh` (0,2–7 с) — он сам
> пропустит уже собранное. Полную сборку запускай только если `preflight.sh` написал «нет» про тулчейн или FFmpeg, и
> предупреди меня, что это ~35 минут.

---

## 9. Мелочи, которые экономят минуты

- `du -sh /var/tmp/xbuild/*` — где место; `ls /var/tmp/xbuild/work/build/gcc.done` — жив ли маркер тулчейна.
- `cmake --build /var/tmp/xbuild/yt360-bld --verbose` — видно, компилируется ли что-то вообще (пустой прогон = 0,18 с).
- Хост-бинарники собираются **без** объектного кэша: `tools/host/build.sh` каждый раз компилирует всё (~12 с). Это
  нормально, дешевле, чем поддерживать зависимости.
- Снимки UI: `/var/tmp/xbuild/hostbuild/uisim <сценарий> <каталог>`, команды сценария `wait N`, `press КНОПКА [раз]`,
  `type текст`, `shot имя`; PPM → PNG через PIL. Снимки делать после `wait ≥0,4` (экранная шторка ещё едет).
- ASan-петля: `OUT=/var/tmp/xbuild/hostasan EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g" bash tools/host/build.sh`.
