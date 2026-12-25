---
name: xbox360-homebrew-development
description: Полный универсальный справочник и учебник для ИИ-агентов по разработке, портированию, редактированию, сборке, быстрой пересборке (общий кэш тулчейна, инкремент, хост-петля без консоли), проверке и релизу Xbox 360 homebrew и системных плагинов на базе xsdk — включая работу в Arena.ai и других облачных песочницах с лимитом места ~128 МБ.
version: 3.0
updated: 2026-12-22
target: Xbox 360 (RGH / JTAG / BadUpdate, retail kernel, PowerPC Xenon big-endian, Xenos GPU)
sdk: xenosworks/xsdk (C17 / C++23)
---

# Справочник по разработке Xbox 360 Homebrew (`xsdk`)

Этот документ спроектирован так, чтобы ИИ-агент или разработчик, получив его в новом чате, мог **сразу** создавать Xbox 360 homebrew с нуля, редактировать и портировать существующие проекты, безопасно собирать кросс-тулчейн (в том числе в облачной песочнице с жёстким лимитом диска) и избегать аппаратных ловушек реальной консоли.

> **Правило живого документа (обязательно):**  
> При каждом новом важном открытии — новой грабле реального железа, изменении в `xsdk` или `xenos-toolchain`, обновлении версий/патчей тулчейна, рабочем флаге, особенности Aurora/Nova/Xenia или проверенном паттерне — **дописывай это в нужный раздел `skill.md`**, обновляй поле `updated` (и `version`) в шапке и добавляй короткую запись в «Журнал изменений» в конце. **Никогда** не записывай сюда OAuth-токены, пароли, IP-адреса пользователей и приватные данные.

> **Правило правовой чистоты:**  
> Все факты о ядре Xbox 360, GPU Xenos, XAM и формате `.xex` берутся **только** из открытых источников (`xenosworks/xsdk` — `docs/GUIDE.md`, `docs/PITFALLS.md`, `docs/HARDWARE.md`, `docs/GETTING_STARTED.md`, `docs/PARITY.md`, `xenos-toolchain/docs/xsc.md`, Xenia, `libxenon`, PowerPC ISA). **Никогда** не используй утекшие материалы или проприетарный Microsoft XDK.

---

## Содержание

1. [Экосистема и выбор стека](#1-экосистема-и-выбор-стека)
2. [Аппаратная архитектура Xbox 360](#2-аппаратная-архитектура-xbox-360)
3. [Работа в Arena.ai и песочницах с лимитом места](#3-работа-в-arenaai-и-песочницах-с-лимитом-места)
4. [Быстрая разработка: кэш, инкремент, хост-петля, релиз](#4-быстрая-разработка-кэш-инкремент-хост-петля-релиз)
5. [Сборка тулчейна и `xsdk` (WSL2/Linux и без `sudo`)](#5-сборка-тулчейна-и-xsdk-wsl2linux-и-без-sudo)
6. [Создание нового homebrew с нуля (готовые шаблоны)](#6-создание-нового-homebrew-с-нуля-готовые-шаблоны)
7. [Справочник подсистем `xsdk` и POSIX](#7-справочник-подсистем-xsdk-и-posix)
8. [Библия граблей Xbox 360 (симптом → причина → решение)](#8-библия-граблей-xbox-360-симптом-причина-решение)
9. [Редактирование, UI под ТВ 720p и портирование](#9-редактирование-ui-под-тв-720p-и-портирование)
10. [Проверка без консоли и отличия Xenia Canary](#10-проверка-без-консоли-и-отличия-xenia-canary)
11. [Отладка на железе, деплой, Aurora и Nova](#11-отладка-на-железе-деплой-aurora-и-nova)
12. [Журнал изменений](#12-журнал-изменений)

---

## 1. Экосистема и выбор стека

**[`xenosworks/xsdk`](https://github.com/xenosworks/xsdk)** — современный открытый SDK с нуля, собирающий неподписанные `.xex` (и системные плагины-DLL) под **розничное ядро (retail kernel)** и дашборды (Aurora, XeXMenu, DashLaunch) для консолей с RGH / JTAG / BadUpdate. В отличие от устаревшего `libxenon` (работает только под XeLL), тайтлы на `xsdk` запускаются прямо из Aurora, видят Guide, сохранения, сеть XAM, аудио и драйвят Xenos GPU напрямую. *(На непрошитой retail-консоли не запустятся — `.xex` не подписаны.)*

### 1.1. Официальные репозитории `xenosworks`

| Репозиторий | Назначение |
|---|---|
| `xsdk` | Ядро SDK (`libxsdk.a`, `libxsdk_plugin.a`), CMake-тулчейн, встроенный компилятор шейдеров `xenos-toolchain` (`xost`/`libxsc.so`), `elf2xex.py`, `xenia_scan.py`, `net_log.py`, сэмплы (`hello`, `triangle`, `cube`, `sound`, `sdl3`, `template`). |
| `glslang-xenon` | Форк Khronos `glslang` 16.3.0 (ветка `xenon`) с фиксами для HLSL SM3 (`fmod` делает truncate, сохраняются `register(bN)` и `register(iN)`). |
| `SDL-xenon` | SDL 3.4.10 поверх `xsdk` (аудио, геймпады, пути, потоки, таймеры). |
| `imgui-xenon` | Dear ImGui поверх GPU-слоя `xsdk` (окна, виджеты, TrueType-шрифты). |
| `FAudio-xenon` | FAudio поверх `xsdk`. |
| `mbedtls-xenon` | Mbed TLS (TLS 1.2) + `programs/xsdk/cacert.pem` (корневые сертификаты Mozilla). |
| `curl-xenon` | `libcurl` поверх `mbedtls-xenon` (HTTP/HTTPS, `AsynchDNS SSL threadsafe`). |
| `vulkan4xenon` | Подмножество Vulkan для Xbox 360 поверх `xsdk`. |
| `mono-xenon` | Mono (ECMA CLI / C# / .NET). |
| `homebrew-app-store` / `homebrew-app-catalogue` | Магазин хоумбрю для Xbox 360 и его подписанный каталог (можно подать своё приложение через PR). |

> **Заметка про `xsdk` PR #25 (статус на 2026-12-17: `open`):** добавляет корректный letterbox на 4:3 (`VdQueryRealVideoMode`), нормальную работу Guide при 1080i, масштабирование 480i/576i, а также полноразмерные скриншоты в Nova и улучшенный splash. Перед сборкой проверь, вмержен ли PR #25 в `main`; если ещё нет и проекту нужен правильный 4:3 / скриншоты Nova — переключайся на `pull/25/head`.

### 1.2. Как выбирать стек под задачу

- **Утилита / простой медиа-клиент / кастомный 2D UI (как ТВ-приложение):** чистый **C17** + `xsdk` напрямую + 1–2 GLSL SDF-шейдера + `stb_image` + (при необходимости) `minimp3`, `cJSON`, `mbedtls-xenon`, `curl-xenon`. Минимальный размер, быстрая C-only сборка тулчейна.
- **Инструмент с меню/формами/отладчик:** `xsdk` (C++23) + `imgui-xenon` (+ `SDL-xenon`).
- **2D/3D игра или порт с ПК:** `xsdk` (C++23) + `SDL-xenon` + `FAudio-xenon` + (GLSL/HLSL или `vulkan4xenon`).
- **Фоновый системный плагин (DashLaunch):** чистый **C** + `xsdk_add_plugin` + `libxsdk_plugin.a` (без `newlib`, без float/VMX!).

### 1.3. Все заголовки `include/xsdk/` (19 файлов)

`audio.h` · `display.h` · `exfat.h` · `gpu.h` · `jit.h` · `kernel.h` · `log.h` · `net.h` · `plugin.h` · `present.h` · `shader.h` · `splash.h` · `system.h` · `terminate.h` · `text.h` · `texture.h` · `thread.h` · `xam.h` · `xsc.h`

---

## 2. Аппаратная архитектура Xbox 360

| Подсистема | Характеристика | Практическое следствие |
|---|---|---|
| **CPU** | PowerPC Xenon, **3 ядра × 2 SMT = 6 аппаратных потоков** | `pthread_create` / `std::thread` стартуют на потоке создателя — разноси вручную. Поток **4** занят аудио-драйвером ядра. |
| **Разрядность и ABI** | 32-bit ILP32 с 64-битными регистрами (`-mpowerpc64`, `-mcall-xsdk`, `EF_PPC_XSDK`) | Указатели 4 байта, но регистры 64-битные. Линковщик отвергнет объекты `-mcall-sysv`. |
| **Порядок байтов** | **Big-Endian** (XEX machine `0x01F2`) | Любые бинарники с ПК (x86 LE) читать побайтово или свапать (`__builtin_bswap16/32/64`). |
| **ОЗУ** | 512 МБ unified RAM (часть занята ядром/XAM) | `malloc` может расти в свободную память; **стек по умолчанию 1 МБ** на поток (большие массивы — только `static` или heap!). |
| **GPU** | ATI/AMD Xenos (унифицированные шейдеры, 256 float4-констант на стадию) | Пиксельные константы **252–255 зарезервированы `xsdk`**. Нет immediate-значений в инструкциях — литералы загружаются из пула констант. |
| **eDRAM** | **10 МиБ** (сюда идут цвет и глубина) | Ничего не попадает на экран/в текстуру до `resolve`. Ширина resolve кратна **32**. Цели >10 МиБ (1080p с depth, MSAA) требуют `xsdk_gpu_begin_tiles`. |
| **GPU-память** | Write-combined физическая память, страницы **64 KiB** | Писать только `volatile uint32_t *` или `memcpy` из `xsdk`. После записи вызывать `xsdk_gpu_invalidate`. Медленно читается с CPU. |
| **Таймер** | `CLOCK_MONOTONIC` = **49.875 MHz** | `sleep` спит до **+1 мс** дольше (1 мс ≈ 1.84–2.0 мс). Анимации считать от `dt`, кадры — от `xsdk_present_begin`. |
| **ФС (FATX)** | Кластеры 16 КБ (HDD) / 32 КБ (USB), **имя файла ≤ 42 символа** | При скачивании во временный `.part` имя должно быть ≤ 37 символов. Нет прав POSIX, нет симлинков. |
| **Диски** | `game:`, `hdd:`, `usb:`/`usb0:`..`usb2:`, `mu:`/`mu0:`..`mu1:`, `dvd:` | Относительный путь = от `game:\` (папка `.xex`). Путь с `/` идёт в ядро как device path (`\Device\Harddisk0\Partition1\...`)! |
| **Аудио** | Фиксированный вывод: **48 кГц, 6 каналов (5.1), float32 BE, planar, 256 сэмплов/кадр** | Каждые **5.33 мс** (~188 Гц) ядро забирает кадр. Всегда заполнять все 6 каналов. |
| **Динамические библиотеки** | Нет (для тайтлов) | Всё линкуется статически в один `.xex` (`BUILD_SHARED_LIBS OFF`). |
| **Векторные регистры** | VMX128 (часть AltiVec отсутствует) | `malloc` всегда выровнен по **16 байт** (`lvx`/`stvx` молча сбрасывают младшие 4 бита адреса!). |
| **Шифрование (TLS)** | Нет аппаратного AES-NI | **ChaCha20-Poly1305 ≈ 8 МБ/с**, **AES-256-GCM ≈ 1.9 МБ/с** на консоли. |

---

## 3. Работа в Arena.ai и песочницах с лимитом места

### 3.1. Чеклист первых 30 секунд

Выполни перед любыми действиями (подробно про кэш, маркеры и инкремент — §4):

```bash
df -h /home/user /var/tmp /tmp
du -sh /home/user
ls -la /home/user /var/tmp/xbuild 2>&1 || true
[ -x /var/tmp/xbuild/xsdk-gcc/bin/powerpc-xsdk-elf-gcc ] && echo "TOOLCHAIN OK" || echo "TOOLCHAIN MISSING"
[ -x /var/tmp/xbuild/xsdk-gcc/bin/glslang ] && echo "GLSLANG OK" || echo "GLSLANG MISSING"
nproc
```

**Сразу сообщи пользователю** (до начала долгой работы):
- Есть ли тулчейн: **цел** → ребилд **`~6–40 с`** (первая сборка с `mbedtls`/`curl` ~3–4 мин); **отсутствует** → полная сборка **`~25–35 мин`** (C-only) или **`~40–50 мин`** (C+C++) на 2 CPU.
- Сколько занято в `/home/user` из лимита **~128 МБ**.

### 3.2. Карта файловой системы и персистентности

| Путь | Сохраняется? | Реальный лимит | Назначение |
|---|---|---|---|
| `/home/user` | **Да** (между ходами/сессиями) | **~128 МБ** и **≤ 10 000 файлов** *(игнорируй `df -h`, JuiceFS показывает ~20 ГБ!)* | Исходники, `release/`, готовые `.zip`, сжатые бэкапы (`backup_*.tar.gz`), кумулятивные патчи, обложки, `skill.md` |
| `/var/tmp` | **Нет** (исчезает при сбросе) | **~15–25 ГБ** (`/dev/root`) | **Весь `/var/tmp/xbuild/`**: тулчейн GCC (1.5 ГБ готовый + ~7 ГБ при сборке), `glslang`, `xsdk`, `mbedtls`, `curl`, рабочая копия и папка сборки |
| `/tmp` | **Нет** | `tmpfs`, **~1 ГБ** | Только мелкие временные файлы (шрифты `.ttf`, референсные скрипты, `diff`). **Никогда не собирай GCC в `/tmp`!** |

Также **не сохраняются** при сбросе песочницы: системные пакеты, фоновые процессы, переменные окружения, история shell и `cwd`.

### 3.3. Папки и файлы, которые снапшот молча пропускает

Снапшот `/home/user` исключает директории с именами:  
`build`, `dist`, `out`, `target`, `coverage`, `node_modules`, `.venv`, `.cache`, `.local`, `__pycache__`, `.next`, `.vite`, `.turbo`, `.npm`, `.pytest_cache`, `.mypy_cache`, `.ruff_cache`, `.arena`, `.nox`, `.nuxt`, `.output`, `.parcel-cache`, `.playwright-cli`, `.svelte-kit`, `.tox`, и файлы `.git/config`, `.git/credentials`, `.git-credentials`, `.netrc`.

- Папку сборки CMake **всегда называй `bld`** (или `build-xsdk`), **никогда `build`**.
- Готовность тулчейна проверяй по самим исполняемым файлам (`powerpc-xsdk-elf-gcc`, `glslang`), а не по stamp-файлам внутри `build/`.

### 3.4. Стратегия «тонкого» воркспейса

1. Держи `/home/user` **на уровне 20–70 МБ** (запас от 128 МБ).
2. **Никогда не храни в `/home/user`:** `xsdk-gcc`, `xsdk-gcc-work`, исходники GCC/binutils/newlib, распакованные `mbedtls-xenon`/`curl-xenon`, `.tar.xz`/`.tar.zst` тарболлы тулчейна, `.obj`/ELF.
3. **Правь и собирай в `/var/tmp/xbuild/`**, а в `/home/user/<project>/` возвращай только изменённые исходники, `release/<title>.xex` и `<project>-deploy.zip`.
4. **Продвижение готовой тестовой сборки без пересборки:** если тестовый `*-test.zip` уже собран и проверен, а `/var/tmp/xbuild/` сбросился — не трать 30 минут на пересборку ради косметики: сделай бэкап, накати патч на `/home/user/<project>/`, перегенерируй ассеты (`gen_assets.py`), скопируй `.xex` из тестового `.zip` (чтобы исходники соответствовали бинарнику!) и предупреди пользователя.
5. **Бэкапы:** пакуй **только** заменяемые исходники в `backup_<ver>.tar.gz` (~300–500 КБ) + сохраняй старый `deploy.zip` (~1.3 МБ). Периодически чисти устаревшие `*-test.zip` и вмерженные `.patch`. Папку `uploads/` не удаляй без явного согласия пользователя.

### 3.5. Гигиена патчей

- **Не запускай `diff -ruN` по всему проекту** (подхватит бинарники, `vendor/`, `release/`, бэкапы).
- Генерируй патч **явно по списку файлов**:
  ```bash
  FILES=(CMakeLists.txt main.c scripts/gen_assets.py src/ui.h src/ui.c src/ui_assets.h src/ym_http.h src/ym_http.c src/ym_api.h src/ym_api.c)
  : > /home/user/changes.patch
  for f in "${FILES[@]}"; do
    diff -u --label "a/$f" --label "b/$f" "$ORIG/$f" "$CUR/$f" >> /home/user/changes.patch || [ $? -eq 1 ]
  done
  patch -d "$ORIG" -p1 --dry-run < /home/user/changes.patch
  ```
- **Исключай тяжёлые автогенерируемые `.c`-файлы** (например `src/ui_assets.c` на 1–2 МБ) — включай только генератор и `.h`, а `.c` перегенерируй на месте и проверяй `diff` по `.h`.

### 3.6. Сеть и коммуникация при долгих сборках

- Внешние API из облака часто возвращают **HTTP 451** (геоблок) — заранее предупреждай пользователя, сверяй контракты с open-source клиентами, логируй HTTP-код и фрагмент тела (`≤ 160` байт), закладывай fallback.
- Долгие сборки (`setup.sh`, `cmake --build` первого раза) запускай **в фоне** (`start_process`), жди через `get_process_output` с `wait_for="exit"` и `wait_timeout <= 160` (не используй `bash` со `sleep`/`curl`-циклами — словишь таймаут!).
- При каждом промежуточном ответе давай 1–2 строки: **текущая стадия + примерный остаток времени (ETA)**.

---

## 4. Быстрая разработка: кэш, инкремент, хост-петля, релиз

Этот раздел — про **скорость и процесс**. Железо, API и грабли — в §2, §6–§8; здесь: что уже собрано, что можно не
собирать, как выглядит дешёвая итерация и как выпускать версию так, чтобы бинарник не врал про себя.

> **Одна фраза, которая экономит полчаса:** кросс-тулчейн, `libxsdk.a`, `glslang` и FFmpeg под PowerPC собираются
> **один раз на машину или песочницу** и переиспользуются всеми проектами. Правка кода — это секунды. Если агент
> собирается запустить что-то со словом «toolchain», он сначала делает префлайт (§4.4) и докладывает, чего именно
> не хватает.

### 4.1. Три скорости и как по ним планировать

| Что | Сколько | Когда случается |
|---|---|---|
| **Полная сборка окружения** | **~25–35 мин** (C-only), ~40–50 мин (C+C++) | только первая сессия, сброс песочницы, смена ветки/версии GCC |
| **Сборка библиотеки** | FFmpeg ~3 мин, `xsdk` ~1 мин, `glslang` ~2–8 мин | только когда нужна именно эта библиотека (новые кодеки, HTTPS, шейдеры) |
| **Сборка приложения** | **0,2–7 с** XEX, ~10–15 с хост | каждый цикл правка → проверка |

Следствия:

- Начинай сессию с префлайта (§4.4) и **в первом же сообщении** скажи пользователю, в какой ты скорости: «тулчейн на
  месте, сборка секунды» или «тулчейна нет, ~30 минут на окружение». Это снимает 90 % раздражения «почему так долго».
- Долгие шаги (сборка тулчейна) — фоновым процессом, ждать событием, а не опросом; в промежуточных ответах давать
  стадию + ETA (§3.6).
- Никогда не «проверяй» окружение пересборкой. Проверка — это `test`/`ls` по маркерам (§4.3).

### 4.2. Топология: общий кэш и N проектов

```
/var/tmp/xbuild/                 ← кэш окружения, общий для ВСЕХ проектов (вне снапшота, §3.2)
├── xsdk-gcc/                    кросс-компилятор + newlib + glslang (≈173 МБ)
├── xsdk/                        исходники SDK, libxsdk.a, cmake/xsdk.cmake, samples/ (≈129 МБ)
├── work/build/gcc.done          маркер «тулчейн собран»
├── ffmpeg-xsdk/                 FFmpeg под PowerPC (≈7 МБ)
├── ffmpeg-host/                 FFmpeg под Linux для хост-петли (≈28 МБ)
├── mbedtls-xenon/ curl-xenon/   HTTPS-стек (по нужде)
├── glslang-xenon/               если собирался отдельно от xsdk
├── <проект>-bld/                каталог CMake конкретного проекта (имя НЕ «build», §3.3)
├── <проект>-host/               бинарники хост-петли
└── hostasan/                    то же с ASan/UBSan

/home/user/<проект>/             ← снапшот: только исходники + release/ + документация
```

- **Шарится:** компилятор, `libxsdk.a`, `cmake/xsdk.cmake`, `glslang`, FFmpeg (PowerPC и хостовый), mbedtls/curl и сам
  репозиторий `xsdk` (в нём `samples/` — рабочие примеры и шаблон нового проекта).
- **Не шарится:** каталог сборки и `release/`. Два проекта в одном каталоге сборки — самый быстрый способ получить
  «собралось не то».
- Переменная `ROOT` — единственная точка настройки. Поменяли `ROOT` — объектники и маркеры «не там», CMake начнёт
  с нуля (не катастрофа, но неожиданные 5–10 с на большом проекте).

### 4.3. Маркеры готовности

Проверяй по **исполняемым файлам и библиотекам**, а не по stamp-файлам внутри `build/` (их легко потерять при
копировании и очистке):

| Что нужно | Маркер (существует → собрано) | Стоимость пересборки |
|---|---|---|
| Компилятор | `$ROOT/xsdk-gcc/bin/powerpc-xsdk-elf-gcc` | 25–35 мин вместе с binutils/newlib |
| SDK | `$ROOT/xsdk/build/libxsdk.a` | ~1 мин (но требует компилятор) |
| Toolchain-файл CMake | `$ROOT/xsdk/cmake/xsdk.cmake` | появляется вместе с клоном `xsdk` |
| Шейдеры | `$ROOT/xsdk-gcc/bin/glslang` | 2–8 мин |
| FFmpeg PowerPC | `$ROOT/ffmpeg-xsdk/lib/libavcodec.a` | ~3 мин (нужен компилятор) |
| FFmpeg хостовый | `$ROOT/ffmpeg-host/lib/libavcodec.a` | ~3 мин (обычный gcc) |
| HTTPS | `$ROOT/mbedtls-xenon/`, `$ROOT/curl-xenon/` | 5–15 мин |
| Патч системных флагов | `grep -- '--system-flags' $ROOT/xsdk/tools/elf2xex.py` | секунды (`git apply`) |
| Сборка проекта | `$ROOT/<проект>-bld/CMakeCache.txt` | секунды…минуты |

Отдельно про патч `SYSTEM_FLAGS` (§7.7): старые ревизии `xsdk` молча игнорируют `SYSTEM_FLAGS 0x40` в
`xsdk_add_xex`, а без флага `INSECURE_SOCKETS` на консоли не открывается ни один сокет (10013). Поэтому патч
накладывается **идемпотентно** (`grep` перед `git apply`), а результат проверяется **по готовому XEX** (§4.10, п. 3),
а не по выводу CMake.

### 4.4. Префлайт: проверка за 0,1 с

Минимальный префлайт для любого проекта — 6 строк:

```bash
ROOT=${ROOT:-/var/tmp/xbuild}
[ -x $ROOT/xsdk-gcc/bin/powerpc-xsdk-elf-gcc ] && echo "toolchain OK"      || echo "toolchain MISSING (~35 мин)"
[ -f $ROOT/xsdk/build/libxsdk.a ]              && echo "libxsdk OK"        || echo "libxsdk MISSING"
[ -f $ROOT/xsdk/cmake/xsdk.cmake ]             && echo "toolchain.cmake OK"|| echo "xsdk clone MISSING"
[ -x $ROOT/xsdk-gcc/bin/glslang ]              && echo "glslang OK"        || echo "glslang MISSING (нужен только для шейдеров)"
[ -f $ROOT/ffmpeg-xsdk/lib/libavcodec.a ]      && echo "ffmpeg PPC OK"     || echo "нет ffmpeg-xsdk (если проект его линкует — ~3 мин)"
grep -q -- '--system-flags' $ROOT/xsdk/tools/elf2xex.py 2>/dev/null && echo "flags patch OK" || echo "flags patch MISSING"
nproc; du -sh /home/user
```

В проекте `yt360` это оформлено скриптом `tools/preflight.sh`: печатает ok/«нет» по каждому маркеру, сверяет версию в
`src/version.h` и `CMakeLists.txt`, показывает состояние каталога сборки и занятое место, в конце — итог («пересобирать
тулчейн не нужно» / «не хватает частей, вот сколько ждать») и код возврата 1 при нехватке. Для нового проекта
скопируйте его и замените имя цели.

### 4.5. Новый проект на готовом тулчейне

Тулчейн уже есть → создание проекта стоит секунды. Опорная точка — шаблон самого SDK:

```bash
ROOT=/var/tmp/xbuild
cp -a $ROOT/xsdk/samples/template/* ~/myapp/     # рабочий main.c (сплэш, GPU, дисплей, выход по Back) + CMakeLists
cd ~/myapp
# переименовать цель: project(title C) → project(myapp C),
#                     add_executable(title main.c) → add_executable(myapp src/main.c),
#                     xsdk_add_xex(title) → xsdk_add_xex(myapp TITLE_ID 0x… VERSION 0.1.0 SYSTEM_FLAGS 0x40)
export PATH=$ROOT/xsdk-gcc/bin:$PATH
cmake -S . -B $ROOT/myapp-bld -DCMAKE_TOOLCHAIN_FILE=$ROOT/xsdk/cmake/xsdk.cmake \
      -DXSDK_TOOLCHAIN=$ROOT/xsdk-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build $ROOT/myapp-bld -j"$(nproc)"       # секунды
```

Правила, которые окупаются сразу:

- Каталог сборки — **вне** проекта и **не** с именем `build` (§3.3). `$ROOT/<имя>-bld` — удобно и безопасно.
- `xsdk_add_xex(... VERSION x.y.z.0)` попадает в заголовок XEX: держите в паре с `src/version.h`, иначе в логе и в
  свойствах файла будут разные числа.
- Линкуйте только нужное: `-DFFMPEG_DIR=$ROOT/ffmpeg-xsdk` и те `.a`, что реально используются. Каждая лишняя
  библиотека — мегабайты в XEX и секунды в линковке.
- Сразу заведите `tools/build.sh` (§4.6) и `tools/preflight.sh` (§4.4): они делают процесс повторяемым и защищают от
  «агент решил пересобрать SDK».
- Полные шаблоны `CMakeLists.txt`, `main.c`, шейдеров и аудио — в §6.

### 4.6. Инкрементальная сборка XEX

Скрипт проекта должен быть скучным и идемпотентным. Логика, проверенная на `yt360` (`tools/build.sh`):

```bash
ROOT=${ROOT:-/var/tmp/xbuild}
NAME=$(sed -n 's/^project(\([A-Za-z0-9_-]*\).*/\1/p' CMakeLists.txt | head -1)
BLD=$ROOT/$NAME-bld
export PATH=$ROOT/xsdk-gcc/bin:$PATH

# 1) тулчейн — ТОЛЬКО если маркеров нет (иначе это 25–35 минут впустую)
if [ ! -x $ROOT/xsdk-gcc/bin/powerpc-xsdk-elf-gcc ] || [ ! -f $ROOT/xsdk/build/libxsdk.a ]; then
  bash tools/setup_toolchain.sh                 # единственный законный долгий шаг
fi
# 2) патч системных флагов — идемпотентно
grep -q -- '--system-flags' $ROOT/xsdk/tools/elf2xex.py ||
  git -C $ROOT/xsdk apply third_party/xsdk/xsdk-system-flags.patch
# 3) зависимости — по маркерам, каждая своим скриптом
[ -f $ROOT/ffmpeg-xsdk/lib/libavcodec.a ] || bash tools/build_ffmpeg.sh
# 4) приложение
cmake -S . -B $BLD -DCMAKE_TOOLCHAIN_FILE=$ROOT/xsdk/cmake/xsdk.cmake \
      -DXSDK_TOOLCHAIN=$ROOT/xsdk-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build $BLD -j"$(nproc)"
# 5) результат — в проект (снапшот сохраняет только /home/user), затем проверка флагов
mkdir -p release && cp $BLD/$NAME.xex release/
python3 tools/check_xex.py release/$NAME.xex     # ожидается «системные флаги 0x61»
```

Замеры (2 CPU, 2026-12-22, проект ~3 400 строк в одном TU):

| Сценарий | Время |
|---|---|
| ничего не изменилось | **0,18 с** |
| правка одного большого `.c` + линковка XEX | **3,4 с** |
| удалить `$ROOT/<проект>-bld` и собрать заново | **7,4 с** |
| пересборка из тех же исходников | тот же sha256 → **сборка воспроизводимая** |

Что реально ускоряет:

- **Осмысленные границы TU.** Один файл на 3 000 строк пересобирается 3 с — нормально; выносить всё в заголовки ради
  «чистоты» нельзя, тогда пересобирается всё.
- **Не трогать `CMakeLists.txt` без нужды:** изменение конфигурации = переконфигурация + иногда полная пересборка.
- **Проверить, что вообще собирается:** `cmake --build $BLD --verbose`, или пустой прогон `cmake --build` (0,18 с).
- **ccache** (если установлен) подключается как `-DCMAKE_C_COMPILER_LAUNCHER=ccache`; выигрыш реальный только на
  повторных «с нуля», на инкременте почти нулевой — не усложняйте ради него сборку.
- **Параллелизм:** `-j$(nproc)`; на 2 CPU больше двух задач GCC смысла не имеет.

### 4.7. Хост-петля: секунды вместо консоли

Самый большой выигрыш даёт не ccache, а **вторая цель сборки обычным gcc**. Правило, которое делает это возможным без
`#ifdef`-ада:

```
src/*_xsdk.c   → платформа под консоль: вывод кадра, звук, ввод, файлы, XAM. В хост-сборку НЕ входит.
src/*_host.c   → та же платформа под Linux (SDL/заглушки). В XEX НЕ входит.
всё остальное  → общая логика (раскладка UI, парсинг API, состояние экранов, субтитры, главы) — оба пути.
```

Что это даёт:

- итерация по интерфейсу — **10–15 с** сборка + мгновенный запуск, без консоли, Xenia и FTP;
- **ASan/UBSan** на той же логике: `EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g"` — ловит
  утечки и UB, которые на консоли выглядят как «мигнуло и вышло»;
- **сценарии нажатий и снимки**: утилита кормит приложение последовательностью команд (`wait 2`, `press DOWN 3`,
  `shot имя`) и сохраняет кадры в PPM/PNG — весь путь UI проверяется за один прогон, а пользователю можно показать
  картинку, а не слова;
- **детерминированные тесты** (`core_test <тема>`) для парсинга API, VTT-субтитров, глав, комментариев — без сети и
  консоли.

Типовой `tools/host-build.sh`:

```bash
OUT=${OUT:-/var/tmp/xbuild/$NAME-host}
FFHOST=${FFHOST:-/var/tmp/xbuild/ffmpeg-host}
CORE=$(ls src/*.c | grep -v '_xsdk\.c$'); HOST=$(ls src/*_host.c 2>/dev/null)
gcc -O2 -g -Wall -Wextra -D_GNU_SOURCE -DHOST_BUILD -Isrc -Ithird_party/cjson $CORE $HOST \
    tools/host/uisim.c -L$FFHOST/lib -lavformat -lavcodec -lswresample -lavutil -lm -lpthread -o $OUT/uisim
```

Ограничение, о котором надо помнить: хост и консоль — **разные** машины по ABI (little vs big endian, другой
планировщик, другой GPU). Хост-прогон доказывает логику, но не доказывает картинку, звук, тайминги и работу XAM.
Итоговую проверку делает пользователь на приставке (§10.3, §11).

### 4.8. Зависимости: FFmpeg, mbedtls, curl, SDL

- Каждая зависимость собирается **своим скриптом** и оставляет маркер в своём каталоге (`$ROOT/<dep>/lib/*.a`);
  сборочный скрипт проекта проверяет маркер, а не «кажется, собирали».
- **Пиннить версию и коммит** в комментарии скрипта (пример: FFmpeg 7.1.5, коммит `2f5e4b9`, патч VMX128 из
  moonlight360 под GPL-3.0). Сторонние патчи хранить в репозитории и **сверять SHA-256** перед применением.
- Пересобирать зависимость имеет смысл только при смене версии, набора кодеков или патча. «Пересобрать FFmpeg, потому
  что приложение не линкуется» — почти всегда неверный вывод: сначала читайте ошибку линковщика.
- Лицензии: статические `.a` попадают в XEX (§7.9, §11.2). GPL/LGPL-зависимости требуют оформления (`LICENSE`,
  `THIRD_PARTY_NOTICES.md`, доступность исходников) — решать в момент добавления, а не перед релизом.
- Не тянуть зависимость «на будущее»: это время сборки, место и вес итогового файла.

### 4.9. Мультипроектность и версии SDK

| Ситуация | Что делать |
|---|---|
| Несколько проектов, один и тот же `xsdk` | **Один** `ROOT`; разные каталоги сборки; общий тулчейн. Ничего не пересобирать. |
| Проекту нужна другая ревизия `xsdk` | Сначала проверить, нельзя ли обойтись **патчем** (`third_party/xsdk/*.patch`) — это секунды и не ломает соседей. |
| Патч невозможен, нужен другой SDK целиком | Второй `ROOT` (`ROOT=/var/tmp/xbuild2`) + полная сборка (~35 мин) **или** второй worktree `xsdk` со своим `libxsdk.a` на том же компиляторе (~1 мин). |
| Обновили `xsdk`, проект собрался странно | Каталог сборки помнит путь к тулчейну: при смене SDK/toolchain нужен `cmake --fresh` или снести `<проект>-bld`. |
| Другие флаги/ABI | Чистый каталог сборки обязателен: старые объектники несовместимы. |

Правило: **инструменты шарим, состояние — нет.** Общий SDK и компилятор — да; общий каталог сборки, общий `release/`,
общий `src/` — никогда.

### 4.10. Релиз-конвейер

Порядок, который не даёт выпустить «врущий» бинарник:

1. **Версия в двух местах**: `src/version.h` (`#define <ПРОЕКТ>_VERSION "x.y.z"`) и `CMakeLists.txt`
   (`xsdk_add_xex(... VERSION x.y.z.0 ...)`). Быстрая проверка: `grep -h VERSION src/version.h CMakeLists.txt`.
2. **Сборка**: `bash tools/build.sh` (секунды, §4.6).
3. **Проверка XEX**: читаем заголовок XEX2 и смотрим системные флаги — ожидается `0x61` (в нём есть `INSECURE_SOCKETS`
   = 0x40). Без этого на консоли не будет сети, и это самая дорогая ошибка релиза (§8, §10.1 п. 9).

   ```python
   header = open(sys.argv[1], 'rb').read(0x1000)
   assert header[:4] == b'XEX2'
   count = struct.unpack_from('>I', header, 0x14)[0]
   entries = dict(struct.unpack_from('>II', header, 0x18 + 8 * i) for i in range(count))
   flags = entries.get(0x00030000, 0)          # HEADER_SYSTEM_FLAGS
   assert flags & 0x40, 'нет INSECURE_SOCKETS'
   ```

4. **Архивы**: два zip — бинарный (`<проект>-<ver>.zip`: `.xex` + README + LICENSE + уведомления) и исходники
   (`<проект>-<ver>-src.zip`). Делать скриптом с фиксированной датой внутри (`zipfile.ZipInfo(date_time=...)`),
   исключая `.git`, `release/`, `*.o`, `*.xex` и каталоги сборки — тогда архивы воспроизводимы по содержимому.
5. **Документация в тот же заход**: README (статус, таблица управления, ограничения), NOTES (запись «версия: тема»),
   `THIRD_PARTY_NOTICES.md` при новых сторонних фактах (§11.2).
6. **Хеши и размеры** в ответе пользователю: `sha256sum` + `stat -c %s` по каждому файлу — иначе «тот ли файл я
   скачал» проверить нечем.
7. **Формат отчёта** о выпуске — §11.3.

### 4.11. Диагностика: дерево решений

**«Сборка идёт 40 минут»**
→ посмотреть, что именно компилируется. Если `gcc`/`newlib`/`binutils` — это полная сборка тулчейна: маркеры не
найдены или другой `ROOT` (§4.3, §4.4). Если `cc1` по исходникам проекта — почти всегда изменился `CMakeLists.txt`
или каталог сборки «поехал».

**«`cmake` не видит компилятор»**
→ `PATH=$ROOT/xsdk-gcc/bin:$PATH` и `-DXSDK_TOOLCHAIN=$ROOT/xsdk-gcc`; `CMakeCache.txt` мог запомнить старый путь —
удалить каталог сборки.

**«XEX собрался, но на консоли нет сети (10013)»**
→ проверить флаги готового файла (§4.10 п. 3). Нет `0x40` → патч `SYSTEM_FLAGS` не применён или `xsdk_add_xex` без
`SYSTEM_FLAGS 0x40`. Применить патч и **пересобрать XEX**, а не тулчейн.

**«Линковщик не находит символ»**
→ сначала проверить маркер библиотеки и совместимость ABI (`-mcall-xsdk`); «пересобрать зависимость» — последняя
гипотеза, а не первая.

**«Собралось, но ведёт себя не так, как ждали»**
→ сравнить `release/*.xex` (sha256, размер) с ожидаемым; убедиться, что `cmake --build` реально компилировал, а не взял
объектники из другого каталога.

**«После перезапуска сессии часть путей исчезла»**
→ что-то лежало в `/tmp` или в каталоге с запрещённым именем (`build`, `out`, … — §3.3). Пересоздать каталог сборки
и пересобрать проект (секунды); тулчейн живёт в `/var/tmp` — если он не выжил, честные 35 минут.

**«Пользователь говорит, что на консоли всё иначе»**
→ это норма, а не баг процесса: приоритет у отчёта с железа. Не переносить выводы симулятора на приставку и наоборот;
отчёты с консоли записывать в `NOTES.md` построчно (версия, сеть, видео, звук, экран, VMX128).

### 4.12. Запреты

1. Не запускать `setup_toolchain.sh` / `build_ffmpeg.sh` «профилактически». Сначала префлайт, потом решение — и с
   предупреждением пользователя о времени.
2. Не удалять `$ROOT` ради места: чистить можно только каталоги сборки, бэкапы, архивы, `.bak`.
3. Не патчить тулчейн под одну функцию (например импорт `XamResetInactivity`): объявлять импорт внутри приложения
   (`src/import_xam.S`) — быстро и не ломает другие проекты.
4. Не переключать `ROOT` между сборками и не держать два каталога сборки у одного проекта.
5. Не вызывать `cmake --fresh` без причины: сначала проверьте, действительно ли сменился тулчейн или SDK.
6. Не тащить `xsdk-gcc`, исходники GCC и `.a` в `/home/user` (§3.4).
7. Не считать «сборка прошла» доказательством работы на консоли: сеть проверяется флагами XEX, железо — только
   железом.
8. Не менять версию в одном месте: версия живёт в двух файлах и в именах архивов.
9. Не запускать `diff -ruN` по всему проекту для патчей — захватит бинарники и бэкапы (§3.5).
10. Не оставлять после себя фоновые процессы и «почти доделанные» каталоги сборки: следующий агент примет их за
    рабочие.

### 4.13. Готовые промпты для другой нейросети

**Полный (в начало сессии):**

> Проект — homebrew на xsdk для Xbox 360. Кросс-тулчейн, `libxsdk.a`, `glslang` и FFmpeg под PowerPC **уже собраны** в
> `/var/tmp/xbuild` (маркеры: `xsdk-gcc/bin/powerpc-xsdk-elf-gcc`, `xsdk/build/libxsdk.a`,
> `ffmpeg-xsdk/lib/libavcodec.a`). **Не пересобирай тулчейн и библиотеки.** Сначала запусти `bash tools/preflight.sh`.
> UI и логику проверяй хост-петлёй (`bash tools/host/build.sh`, ~12 с); XEX собирай только через
> `bash tools/build.sh` (секунды) — он сам пропустит уже собранное. Полную сборку запускай лишь если префлайт пишет
> «нет» про тулчейн/FFmpeg, и заранее предупреди, что это ~35 минут. После сборки проверяй флаги XEX
> (`tools/check_xex.py`, ожидается `0x61`). Не утверждай, что что-то проверено на консоли, если проверено только на
> симуляторе.

**Краткий (одна строка в любой чат):**

> xsdk-тулчейн уже собран в `/var/tmp/xbuild` — не пересобирай его; собирай проект через `cmake --build` на готовом
> кэше, сначала прогони `tools/preflight.sh`.

**Аварийный (когда агент уже полез собирать заново):**

> Стоп. Тулчейн и FFmpeg не пересобирать. Проверь маркеры `ls /var/tmp/xbuild/{xsdk-gcc/bin/powerpc-xsdk-elf-gcc,
> xsdk/build/libxsdk.a,ffmpeg-xsdk/lib/libavcodec.a}` — если они на месте, «отсутствующий компилятор» это ошибка
> `PATH`/`ROOT`/каталога сборки. Исправь путь и пересобери только приложение.

---

## 5. Сборка тулчейна и `xsdk` (WSL2/Linux и без `sudo`)

### 5.1. Почему нельзя использовать «ванильный» GCC

`xsdk` использует `powerpc-xsdk-elf` на базе `binutils-2.47`, `gcc-15.3.0`, `newlib-4.6.0.20260123`, но с **3 обязательными патчами** в `xsdk/tools/toolchain/` (`binutils-xsdk.patch`, `gcc-xsdk.patch`, `newlib-xsdk.patch`) и встроенными **`SPECS`**:
- `-D__XSDK__` — включает POSIX-объявления `pthread`/`dirent` из `newlib-xsdk.patch`.
- `-D__DYNAMIC_REENT__` — отдельные `errno` и stdio на поток через `__getreent`.
- `-mpowerpc64` — полные 64-битные регистры под `-mcall-xsdk` (и inline 64-bit атомики `ldarx`/`stdcx.`).
- `-ffixed-cr2` .. `-ffixed-cr7` — оставляет GCC только CR0/CR1, чтобы почти не генерировалась инструкция `mcrf` (которую Xenia пропускает).
- `%{!ftree-vectorize:-fno-tree-vectorize}` — избегает отсутствующих на Xenon инструкций AltiVec.
- `-fno-optimize-sibling-calls -fno-reorder-blocks-and-partition` — Xenia иначе неверно находит конец функции.
- **`-fno-gcse`** — **критично!** Без него RTL PRE в GCC 15.3 неверно компилирует 32-битный код с `-mpowerpc64` и теряет копию указателя (передаёт `0`).
- `--with-cpu=cell --disable-tls --enable-initfini-array` — конструкторы в `.init_array` (которые вызывает `start.c`).
- `EF_PPC_XSDK` — линковщик проверяет ABI и отказывается линковать `-mcall-sysv` объекты.
- `-mcheck-fpr-alignment` — переводит невыровненные `float`-чтения через integer-регистры (на консоли `lfs`/`lfd` с невыровненного адреса вызывает fault).

**Вывод:** **всегда** собирай тулчейн на основе **родного `xsdk/tools/toolchain/build.sh`**, никогда не пиши `configure` без его патчей и `SPECS`!

### 5.2. Вариант A: Локальный Linux или WSL2 (с `sudo` и `ninja`)

> В Windows запускай команды через **PowerShell**: `wsl.exe -d Debian --exec bash -c '...'` (Git Bash портит абсолютные пути). Клонируй всё **внутри файловой системы WSL** (`~/`), а не в `/mnt/c` (в разы быстрее). Нужно ~10 ГБ свободно, CMake ≥ 3.25, Python ≥ 3.11.

```bash
sudo apt update && sudo apt install -y build-essential bison flex texinfo \
  libgmp-dev libmpfr-dev libmpc-dev curl xz-utils patch python3 cmake ninja-build git zip

git clone https://github.com/xenosworks/xsdk.git ~/xsdk
# Опционально PR #25 (если ещё не вмержен и нужен 4:3 letterbox / Nova screenshots):
# git -C ~/xsdk fetch origin pull/25/head:pr25 && git -C ~/xsdk checkout pr25

# 1. Тулчейн (C и C++, ~1.5 ГБ после сборки; work ~7 ГБ потом можно удалить)
bash ~/xsdk/tools/toolchain/build.sh

# 2. glslang-xenon (обязателен для HLSL SM3; для GLSL тоже используется)
git clone --depth 1 --branch xenon https://github.com/xenosworks/glslang-xenon.git ~/glslang-xenon
cd ~/glslang-xenon && python3 update_glslang_sources.py
cmake -S . -B bld -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_OPT=ON \
  -DSPIRV_SKIP_EXECUTABLES=ON -DGLSLANG_TESTS=OFF
cmake --build bld
cp bld/StandAlone/glslang ~/xsdk-gcc/bin/
rm -rf bld External

# 3. xsdk (libxsdk.a + build/host/libxsc.so + тесты + libxsdk_plugin.a)
make -C ~/xsdk -j"$(nproc)"
```

### 5.3. Вариант B: Облачная песочница (без `sudo`, `ninja`, `makeinfo`, `libmpfr-dev`)

Типичное состояние Debian-песочницы:
- **Есть:** `gcc`, `g++`, `make`, `cmake` (3.31+), `git`, `curl`, `wget`, `python3` (3.13+), `patch`, `diff`, `zip`, `unzip`, `tar`, `xz`, `zstd`, Python-модули `PIL`, `fontTools`, `numpy`.
- **Нет (или без прав):** `sudo`/`apt`, `ninja`, `clang`, `xxd`, `flex`, `bison`, `makeinfo` (`texinfo`), `libgmp-dev`/`libmpfr-dev`/`libmpc-dev`, `glslang-tools`, `freetype`.

> **Не запускай** штатные `scripts/bootstrap-xsdk.sh` из репозиториев вслепую — они обычно зовут `sudo apt-get`, `ninja-build` и пишут в `$HOME`.

Ключевые адаптации родного `tools/toolchain/build.sh`:
1. После распаковки GCC запустить `./contrib/download_prerequisites --no-isl` (подтянет GMP/MPFR/MPC прямо внутрь GCC без системных `-dev` пакетов и без `isl`).
2. Экспортировать `MAKEINFO=true` (обходит отсутствие `texinfo`). *(В релизных тарболлах GCC/binutils парсеры `bison`/`flex` уже сгенерированы.)*
3. Экспортировать `CFLAGS="-O2" CXXFLAGS="-O2" CFLAGS_FOR_BUILD="-O2" CXXFLAGS_FOR_BUILD="-O2" CFLAGS_FOR_TARGET="-O2"` — отключает `-g` при сборке компилятора (быстрее и на гигабайты меньше).
4. Для **C-only** проектов (`BUILD_CXX=0`): заменить `--enable-languages=c,c++` на `--enable-languages=c --disable-lto --disable-libatomic` и удалить `-lstdc++` из `xsdk/cmake/xsdk.cmake` (экономит ~15–20 мин). Для **C++** проектов (ImGui, SDL3 C++, C++23) ставить `BUILD_CXX=1` и `-lstdc++` **не трогать**.
5. В `xsdk` собирать **только нужные цели** (`build/libxsdk.a build/host/libxsc.so`, плюс `build/libxsdk_plugin.a` для плагинов) и передавать `TOOLCHAIN="$PREFIX/bin/powerpc-xsdk-elf-"`.
6. **`glslang` нужен всегда** (для компиляции `.vert`/`.frag` и `*_vs/ps.hlsl` в SPIR-V перед `libxsc.so`). Если проект **не** использует HLSL, можно сэкономить пару минут: собрать `glslang-xenon` с `-DENABLE_OPT=OFF` (для GLSL) или скачать готовый Linux-релиз Khronos `glslang` 16.3.0. **Для HLSL** обязателен `glslang-xenon` с `-DENABLE_OPT=ON` (Khronos-версия даёт неверный `fmod` и сбивает `b#`/`i#`, причём сообщает ту же строку версии `16.3.0`!).
7. **`mbedtls-xenon` и `curl-xenon`:** если `CMakeLists.txt` проекта подключает их через `add_subdirectory(...)`, их достаточно **только склонировать** (для `mbedtls-xenon` обязательно `--recurse-submodules`, иначе пропадёт `3rdparty/p256-m`). Отдельно собирать не нужно!
8. **Нет `ninja`:** просто не передавай `-G Ninja` (CMake использует `Unix Makefiles`, дальше `cmake --build ... -j"$(nproc)"`).

#### Готовый скрипт `/var/tmp/xbuild/setup.sh`

```bash
#!/usr/bin/env bash
set -euo pipefail

ROOT=/var/tmp/xbuild
PREFIX="$ROOT/xsdk-gcc"
WORK="$ROOT/work"
LOGS="$WORK/logs"
JOBS="$(nproc)"

# Параметры (можно переопределять через env):
USE_PR25="${USE_PR25:-1}"          # 1 = xsdk PR #25 (4:3 letterbox, Nova screenshots), 0 = main
BUILD_CXX="${BUILD_CXX:-0}"        # 0 = C-only (~25-35 мин), 1 = C+C++ (~40-50 мин)
BUILD_GLSLANG="${BUILD_GLSLANG:-1}" # 1 = собрать glslang-xenon
GLSLANG_OPT="${GLSLANG_OPT:-ON}"   # ON обязателен для HLSL; OFF быстрее для чистого GLSL
CLONE_NET="${CLONE_NET:-1}"        # 1 = склонировать mbedtls-xenon и curl-xenon
BUILD_PLUGIN_LIB="${BUILD_PLUGIN_LIB:-0}"

export PREFIX WORK JOBS
export PATH="$PREFIX/bin:$PATH"
export MAKEINFO=true
export CFLAGS="-O2" CXXFLAGS="-O2"
export CFLAGS_FOR_BUILD="-O2" CXXFLAGS_FOR_BUILD="-O2"
export CFLAGS_FOR_TARGET="-O2" CXXFLAGS_FOR_TARGET="-O2"

mkdir -p "$ROOT" "$LOGS"
log() { echo "[$(date '+%H:%M:%S')] $*"; }

# STAGE 1: xsdk (включает xenos-toolchain внутри)
log "STAGE 1/4: xsdk"
if [ ! -f "$ROOT/xsdk/cmake/xsdk.cmake" ]; then
  rm -rf "$ROOT/xsdk"
  git clone --depth 1 https://github.com/xenosworks/xsdk.git "$ROOT/xsdk"
  if [ "$USE_PR25" = "1" ]; then
    git -C "$ROOT/xsdk" fetch --depth 1 origin pull/25/head:pr25
    git -C "$ROOT/xsdk" checkout pr25
  fi
fi

# STAGE 2: тулчейн на основе родного xsdk/tools/toolchain/build.sh (со всеми патчами и SPECS!)
log "STAGE 2/4: toolchain (BUILD_CXX=$BUILD_CXX, ~20-30 min on 2 CPU)"
if [ ! -f "$WORK/build/gcc.done" ]; then
  TC_PATCHED="$WORK/build-tc.sh"
  cp "$ROOT/xsdk/tools/toolchain/build.sh" "$TC_PATCHED"
  python3 - "$TC_PATCHED" "$ROOT/xsdk/tools/toolchain" "$BUILD_CXX" <<'PY'
import sys
p, here, cxx = sys.argv[1], sys.argv[2], sys.argv[3]
s = open(p).read()
# Указываем оригинальную папку с *.patch
s = s.replace('HERE="$(cd "$(dirname "$0")" && pwd)"', f'HERE="{here}"')
# После распаковки GCC тянем GMP/MPFR/MPC (без системных -dev пакетов и без isl)
s = s.replace(
    'unpack "$GCC" gcc-xsdk.patch',
    'unpack "$GCC" gcc-xsdk.patch\n\t[ -d "$GCC/gmp" ] || (cd "$GCC" && ./contrib/download_prerequisites --no-isl)'
)
# Передаём MAKEINFO=true внутрь make
s = s.replace('make -j"$JOBS" $targets', 'make -j"$JOBS" MAKEINFO=true $targets')
s = s.replace('make $installs', 'make MAKEINFO=true $installs')
# C-only оптимизация
if cxx != "1":
    s = s.replace(
        '--enable-languages=c,c++ --enable-threads=posix',
        '--enable-languages=c --enable-threads=posix --disable-lto --disable-libatomic'
    )
    s = s.replace(
        'configure_and_make gcc "$WORK/src/$GCC" all install --',
        'configure_and_make gcc "$WORK/src/$GCC" "all-gcc all-target-libgcc" "install-gcc install-target-libgcc" --'
    )
open(p, 'w').write(s)
PY
  bash "$TC_PATCHED"
  # Освобождаем ~7 ГБ временных объектных файлов после успешной сборки (ставит .done-метки)
  rm -rf "$WORK/build/binutils" "$WORK/build/gcc-stage1" "$WORK/build/newlib" "$WORK/build/gcc" "$WORK/src"/*.tar.*
fi
log "toolchain ready: $("$PREFIX/bin/powerpc-xsdk-elf-gcc" --version | head -1)"

if [ "$BUILD_CXX" != "1" ]; then
  sed -i 's/ -lstdc++//g' "$ROOT/xsdk/cmake/xsdk.cmake"
fi

# STAGE 3: glslang-xenon
log "STAGE 3/4: glslang-xenon (ENABLE_OPT=$GLSLANG_OPT, ~2-5 min)"
if [ "$BUILD_GLSLANG" = "1" ] && [ ! -x "$PREFIX/bin/glslang" ]; then
  if [ ! -d "$ROOT/glslang-xenon" ]; then
    git clone --depth 1 --branch xenon https://github.com/xenosworks/glslang-xenon.git "$ROOT/glslang-xenon"
  fi
  cd "$ROOT/glslang-xenon"
  [ -d External/spirv-tools ] || python3 update_glslang_sources.py
  cmake -S . -B bld -DCMAKE_BUILD_TYPE=Release -DENABLE_OPT="$GLSLANG_OPT" \
    -DSPIRV_SKIP_EXECUTABLES=ON -DGLSLANG_TESTS=OFF >"$LOGS/glslang-cfg.log" 2>&1
  cmake --build bld -j"$JOBS" >"$LOGS/glslang-make.log" 2>&1
  cp bld/StandAlone/glslang "$PREFIX/bin/glslang"
  rm -rf "$ROOT/glslang-xenon"
fi
[ -x "$PREFIX/bin/glslang" ] && log "glslang ready: $("$PREFIX/bin/glslang" --version | head -1)"

# STAGE 4: libxsdk.a + host/libxsc.so (+ опционально mbedtls/curl)
log "STAGE 4/4: xsdk + libs (~1-2 min)"
XSDK_TARGETS="build/libxsdk.a build/host/libxsc.so"
[ "$BUILD_PLUGIN_LIB" = "1" ] && XSDK_TARGETS="$XSDK_TARGETS build/libxsdk_plugin.a"
make -C "$ROOT/xsdk" -j"$JOBS" TOOLCHAIN="$PREFIX/bin/powerpc-xsdk-elf-" $XSDK_TARGETS >"$LOGS/xsdk.log" 2>&1

if [ "$CLONE_NET" = "1" ]; then
  if [ ! -f "$ROOT/mbedtls-xenon/3rdparty/p256-m/CMakeLists.txt" ]; then
    rm -rf "$ROOT/mbedtls-xenon"
    git clone --depth 1 --recurse-submodules https://github.com/xenosworks/mbedtls-xenon.git "$ROOT/mbedtls-xenon"
  fi
  [ -d "$ROOT/curl-xenon" ] || git clone --depth 1 https://github.com/xenosworks/curl-xenon.git "$ROOT/curl-xenon"
fi

log "ALL DONE"
```

### 5.4. Ориентировочные тайминги (2 CPU)

| Стадия | Время |
|---|---|
| `binutils-2.47` | ~2–3 мин |
| `gcc-15.3.0` stage 1 (C) | ~6–8 мин |
| `newlib-4.6.0.20260123` | ~2–3 мин |
| `gcc-15.3.0` stage 2 (C-only / C+C++) | ~6–8 мин / ~20–25 мин |
| `glslang-xenon` (`ENABLE_OPT=ON` / `OFF`) | ~4–6 мин / ~2 мин |
| `xsdk` (`libxsdk.a` + `libxsc.so`) | ~1 мин |
| Первая сборка проекта (с `mbedtls` + `curl`) | ~3–4 мин |
| **Инкрементальная пересборка проекта** | **~6–15 с** |

Замер 2026-12-22 (Arena, 2 CPU / 1.9 ГБ, C-only + `glslang` `ENABLE_OPT=ON`): **всего 35 мин** — binutils ~1.5, gcc stage 1 ~12, newlib <1, gcc stage 2 ~12, `glslang` ~7.5, `xsdk` <1. Планируй по этой цифре, а не по минимумам таблицы.

### 5.5. Конфигурация и сборка проекта

```bash
export PATH="/var/tmp/xbuild/xsdk-gcc/bin:$PATH"
rm -rf /var/tmp/xbuild/proj-src
cp -a /home/user/<project> /var/tmp/xbuild/proj-src

cmake -S /var/tmp/xbuild/proj-src -B /var/tmp/xbuild/proj-bld \
  -DCMAKE_TOOLCHAIN_FILE=/var/tmp/xbuild/xsdk/cmake/xsdk.cmake \
  -DXSDK_TOOLCHAIN=/var/tmp/xbuild/xsdk-gcc \
  -DMBEDTLS_XENON_DIR=/var/tmp/xbuild/mbedtls-xenon \
  -DCURL_XENON_DIR=/var/tmp/xbuild/curl-xenon \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo

cmake --build /var/tmp/xbuild/proj-bld -j"$(nproc)"
```

> Смена тулчейна в уже существующей папке сборки требует `cmake --fresh`.

---

## 6. Создание нового homebrew с нуля (готовые шаблоны)

### 6.1. Рекомендуемая структура проекта

```text
mytitle/
├── CMakeLists.txt
├── main.c                  # точка входа, цикл кадров, ввод, экраны
├── ui.vert / ui.frag       # шейдеры (GLSL 4.50 или *_vs.hlsl / *_ps.hlsl)
├── src/                    # модули (ui, api, http, audio/player, assets)
├── vendor/                 # header-only/маленькие либы (cJSON, stb_image, minimp3)
├── scripts/                # gen_assets.py, package.sh
├── release/                # mytitle.xex (+ cacert.pem если есть HTTPS)
└── mytitle-deploy.zip      # готовый архив для консоли
```

### 6.2. `CMakeLists.txt` (с шейдерами, Title ID и опционально HTTPS)

```cmake
cmake_minimum_required(VERSION 3.25)
project(mytitle C)

# Опционально: HTTPS через add_subdirectory (mbedtls-xenon + curl-xenon)
# set(MBEDTLS_XENON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../mbedtls-xenon" CACHE PATH "")
# set(CURL_XENON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../curl-xenon" CACHE PATH "")
# set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
# set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
# add_subdirectory("${MBEDTLS_XENON_DIR}" mbedtls)
# set(MBEDTLS_INCLUDE_DIR "${MBEDTLS_XENON_DIR}/include" CACHE STRING "")
# set(MBEDTLS_LIBRARY mbedtls CACHE STRING "")
# set(MBEDX509_LIBRARY mbedx509 CACHE STRING "")
# set(MBEDCRYPTO_LIBRARY mbedcrypto CACHE STRING "")
# set(CURL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
# set(CURL_BUILD_TESTING OFF CACHE BOOL "" FORCE)
# set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
# add_subdirectory("${CURL_XENON_DIR}" curl)

add_executable(mytitle main.c)
set_target_properties(mytitle PROPERTIES C_STANDARD 17 C_EXTENSIONS ON)
target_compile_options(mytitle PRIVATE -Wall -Wextra -Werror)
# Для сторонних однофайловых библиотек (minimp3, stb_image) можно снять -Werror:
# set_source_files_properties(src/img_impl.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")

# Все шейдеры цели передаются ОДНИМ вызовом -> генерирует mytitle_shaders.h
xsdk_add_shaders(mytitle ui.vert ui.frag)

# Уникальный TITLE_ID обязателен, чтобы сохранения не пересекались с 0x5853444B!
xsdk_add_xex(mytitle
	TITLE_ID 0x584D0001
	NAME "My Xbox 360 Title"
	VERSION 0.1.0.0
	SYSTEM_FLAGS 0x40   # если есть сеть! нужен патч xsdk, см. §7.7
)

# Если используется HTTPS:
# configure_file("${MBEDTLS_XENON_DIR}/programs/xsdk/cacert.pem" cacert.pem COPYONLY)
```

*(Имя цели `mytitle` задаёт имя `mytitle.xex` и файла лога `mytitle.log`. CMake автоматически выставляет `XSDK TRUE`, а компилятор — `__XSDK__`.)*

### 6.3. Базовый скелет `main.c` (жизненный цикл + self-check + readback)

```c
#include <stdbool.h>
#include <stdint.h>

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/splash.h"
#include "xsdk/texture.h"
#include "xsdk/xam.h"

// НИКОГДА не смешивай цвета (> INT_MAX) и размеры в одном enum (иначе -SIZE станет unsigned)!
static const uint32_t CLEAR_ARGB = 0xFF12141A;
enum { BUFFERS = 3, SWAP_INTERVAL = 1, BEGIN_TIMEOUT_MS = 5000, MAX_WIDTH = 1280 };
// BEGIN_TIMEOUT_MS >= 5000: первое открытие Guide задерживает кадр до 2.7 с!

static uint32_t g_pass, g_fail;
static void check(const char *name, bool ok) {
	xsdk_log_write("%s: %s", ok ? "PASS" : "FAIL", name);
	g_pass += ok; g_fail += !ok;
}

// Чтение пикселя из resolved-буфера как 0xAARRGGBB (в памяти он лежит как tiled B,G,R,A = 0xBBGGRRAA).
static uint32_t frame_pixel(uint32_t addr, uint32_t w, uint32_t h, uint32_t x, uint32_t y) {
	XsdkTexture fb;
	if (w > MAX_WIDTH || !NT_SUCCESS(xsdk_texture_init(&fb, XSDK_FORMAT_A8R8G8B8, w, h, 1, true)))
		return 0;
	xsdk_texture_attach(&fb, xsdk_present_pixels(addr));
	static uint32_t row[MAX_WIDTH]; // static, не на стек!
	xsdk_texture_download_rows(&fb, 0, y, 1, row, sizeof row);
	return __builtin_bswap32(row[x]);
}

int main(void) {
	xsdk_log_write("mytitle: start (0.1.0.0)");
	// xsdk_splash_begin() открывает GPU и держит логотип до первого кадра xsdk_present_open()
	NTSTATUS st = xsdk_splash_begin();
	if (!NT_SUCCESS(st)) {
		xsdk_log_write("mytitle: xsdk_splash_begin failed: 0x%08X", (unsigned)st);
		st = xsdk_gpu_open();
		if (!NT_SUCCESS(st)) return 1;
	}
	uint32_t w = 0, h = 0;
	st = xsdk_present_open(XSDK_DISPLAY_720P, BUFFERS, SWAP_INTERVAL, &w, &h);
	if (!NT_SUCCESS(st)) {
		xsdk_log_write("mytitle: xsdk_present_open failed: 0x%08X", (unsigned)st);
		return 1;
	}
	xsdk_log_write("mytitle: display %ux%u", (unsigned)w, (unsigned)h);

	for (uint32_t frame = 0;; frame++) {
		const bool guide_open = xsdk_system_ui_open();
		INPUT_STATE in = { 0 };
		if (!guide_open && XamInputGetState(0, 0, &in) == ERROR_SUCCESS) {
			// Обработка ввода (не выходить, пока guide_open == true!)
			if (in.gamepad.buttons & INPUT_GAMEPAD_BACK) break; // спросить пользователя, нужен ли выход по BACK
		}

		uint32_t addr = 0;
		st = xsdk_present_begin(&addr, BEGIN_TIMEOUT_MS);
		if (!NT_SUCCESS(st)) {
			xsdk_log_write("mytitle: present_begin failed: 0x%08X", (unsigned)st);
			break;
		}
		// Важно: всегда продолжать present, даже если guide_open (иначе Guide замёрзнет)!
		xsdk_gpu_set_target(w, h);
		// ... рисуем ...
		// resolve копирует eDRAM в addr, затем очищает eDRAM цветом CLEAR_ARGB для СЛЕДУЮЩЕГО кадра.
		xsdk_gpu_resolve(addr, w, h, CLEAR_ARGB);

		// frame 0 содержит старый мусор eDRAM; frame 1 — первый чистый кадр.
		if (frame == 1) {
			if (NT_SUCCESS(xsdk_gpu_wait(xsdk_gpu_fence(), 1000)))
				check("first frame cleared", frame_pixel(addr, w, h, w / 2, h / 2) == CLEAR_ARGB);
		}
		xsdk_present_end();
	}

	xsdk_present_close();
	xsdk_gpu_close();
	xsdk_log_write("checks: %u passed, %u failed", (unsigned)g_pass, (unsigned)g_fail);
	return 0;
}
```

### 6.4. GLSL 4.50 для 2D UI (SDF, с учётом багов `xsc` и пиксельных центров D3D9)

**`ui.vert`** — на CPU вызывай `xsdk_gpu_set_viewport(-0.5f, -0.5f, (float)w, (float)h, 0.0f, 1.0f);` и передавай `to_clip = { 2.0f/w, -2.0f/h, -1.0f, 1.0f }`:
```glsl
#version 450
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;
layout(push_constant) uniform Push { vec4 to_clip; } pc;
layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_uv;
void main() {
	v_color = a_color;
	v_uv = a_uv;
	gl_Position = vec4(a_pos.x * pc.to_clip.x + pc.to_clip.z,
	                   a_pos.y * pc.to_clip.y + pc.to_clip.w, 0.0, 1.0);
}
```

**`ui.frag` (фрагмент SDF):**
```glsl
#version 450
layout(set = 0, binding = 0) uniform sampler2D u_tex;
// ВАЖНО: в xsdk/xsc избегай length(vec2) и dot(vec2, vec2) — они могут компилироваться в dp4 и протекать из .zw!
// Пиши явную скалярную математику:
float sd_round_box(float px, float py, float cx, float cy, float hw, float hh, float r) {
	float rr = min(r, min(hw, hh));
	float dx = abs(px - cx) - (hw - rr);
	float dy = abs(py - cy) - (hh - rr);
	float mx = max(dx, 0.0), my = max(dy, 0.0);
	return sqrt(mx * mx + my * my) + min(max(dx, dy), 0.0) - rr;
}
```

### 6.5. Загрузка шейдеров и безопасная запись вершин

```c
#include "mytitle_shaders.h"
// location 0 = POSITION, 1 = COLOR, 2 = TEXCOORD[0], 3 = TEXCOORD[1]...
static const XsdkVertexElement layout[] = {
	{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 0 },
	{ .usage = XSDK_USAGE_COLOR,    .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 8 },
	{ .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 24 },
};
XsdkShader vs = { 0 }, ps = { 0 };
xsdk_shader_load(&vs, ui_vert.container, ui_vert.container_bytes);
xsdk_shader_load(&ps, ui_frag.container, ui_frag.container_bytes);
xsdk_shader_set_vertex_layout(&vs, layout, 3, (const uint32_t[]){ 32 });

// Запись в GPU-память: только volatile uint32_t* или memcpy из xsdk!
volatile uint32_t *vb = xsdk_gpu_alloc(vb_bytes);
uint32_t words[N];
memcpy(words, cpu_verts, sizeof words);
for (size_t i = 0; i < N; i++) vb[i] = words[i];
xsdk_gpu_invalidate(xsdk_gpu_address(vb), vb_bytes);

// Каждый кадр после xsdk_gpu_set_target():
xsdk_gpu_set_shaders(&vs, &ps);
xsdk_built_shader_set_literals(&ui_vert); // ОБЯЗАТЕЛЬНО после каждой смены шейдера!
xsdk_built_shader_set_literals(&ui_frag);
xsdk_gpu_set_vertex_constants(UI_VERT_PUSH, to_clip, UI_VERT_PUSH_REGISTERS);
xsdk_gpu_set_vertices(0, xsdk_gpu_address(vb), vb_bytes);
xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, vert_count);
```

### 6.6. Аудио-фидер (`xsdk_audio_*`)

```c
#include "xsdk/audio.h"
#include "xsdk/thread.h"

static uint32_t audio_feeder(void *ctx) {
	(void)ctx;
	for (;;) {
		float *frame = NULL;
		NTSTATUS st = xsdk_audio_next_frame(200, &frame); // 1-й вызов поднимет приоритет до +1
		if (st == STATUS_IO_TIMEOUT) continue;
		if (st != STATUS_SUCCESS) return 0; // xsdk_audio_close() вернёт STATUS_INVALID_HANDLE
		// 6 каналов planar (FL, FR, C, LFE, BL, BR), 256 float BE сэмплов, 48 кГц.
		// Слоты переиспользуются — обязательно заполнять ВСЕ 6 каналов!
		volatile float *out = frame;
		for (uint32_t s = 0; s < XSDK_AUDIO_FRAME_SAMPLES; s++) {
			float l = 0.0f, r = 0.0f; // декодировать/смешать сюда
			out[XSDK_AUDIO_FRONT_LEFT  * XSDK_AUDIO_FRAME_SAMPLES + s] = l;
			out[XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES + s] = r;
			out[XSDK_AUDIO_CENTER      * XSDK_AUDIO_FRAME_SAMPLES + s] = 0.0f;
			out[XSDK_AUDIO_LFE         * XSDK_AUDIO_FRAME_SAMPLES + s] = 0.0f;
			out[XSDK_AUDIO_BACK_LEFT   * XSDK_AUDIO_FRAME_SAMPLES + s] = 0.0f;
			out[XSDK_AUDIO_BACK_RIGHT  * XSDK_AUDIO_FRAME_SAMPLES + s] = 0.0f;
		}
		xsdk_audio_queue_frame();
	}
}
// Запуск: xsdk_audio_open(0); // 0 = 8 кадров вперёд (43 мс), макс. 16
//         xsdk_thread_create_on(&h, 0, audio_feeder, NULL, 3); // отдельный поток от main (0) и ядра аудио (4)
// Стоп:   xsdk_audio_close(); NtWaitForSingleObjectEx(h, USER_MODE, 0, &timeout); NtClose(h);
```

### 6.7. Быстрые загрузки и синхронизация UTC по HTTP `Date:`

```c
// 1. Повышаем лимиты сокетов XAM (до 232 сокетов, буферы до 63 КБ; по умолчанию 16 КБ ≈ 0.6–1.6 МБ/с!)
#include "xsdk/net.h"
const XsdkNetworkLimits xsdk_network_limits = {
	.stream_sockets = 64, .datagram_sockets = 16, .receive_kb = 63, .send_kb = 63,
};
// На сокете загрузки (через curl CURLOPT_SOCKOPTFUNCTION) ставьте SO_RCVBUF = 255 * 1024 -> 5–8 МБ/с!
// ВАЖНО (docs/HARDWARE.md): 255 КБ (максимум SO_RCVBUF) пул XAM гарантирует только для ОДНОГО сокета
// одновременно — не ставьте 255 КБ на обложки/API и не запускайте префетч, пока активен аудиострим.

// 2. Синхронизация UTC без strptime/timegm/gmtime (алгоритмы Howard Hinnant):
static int64_t days_from_civil(int y, unsigned m, unsigned d) {
	y -= (m <= 2u);
	const int era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = (unsigned)(y - era * 400);
	const unsigned doy = (153u * (m > 2u ? m - 3u : m + 9u) + 2u) / 5u + d - 1u;
	return (int64_t)era * 146097 + (int64_t)(yoe * 365u + yoe / 4u - yoe / 100u + doy) - 719468;
}
static void civil_from_days(int64_t z, int *y_out, unsigned *m_out, unsigned *d_out) {
	z += 719468;
	const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned doe = (unsigned)(z - era * 146097);
	const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
	const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
	const unsigned mp = (5u * doy + 2u) / 153u;
	*d_out = doy - (153u * mp + 2u) / 5u + 1u;
	*m_out = mp + (mp < 10u ? 3u : -9u);
	*y_out = (int)yoe + (int)era * 400 + (*m_out <= 2u);
}
// В CURLOPT_HEADERFUNCTION ловим "Date: Sun, 06 Nov 1994 08:49:37 GMT", вычисляем
// clock_offset_s = server_epoch - mono_seconds() под мьютексом (созданным pthread_mutex_init).
```

### 6.8. Системный плагин (DashLaunch DLL)

```cmake
add_library(myplugin OBJECT plugin.c)
# На ядре 17559 диапазон 0x91429000–0x91680000 свободен (между hud.xex и ximecore.xex). Выравнивание 4 КБ!
xsdk_add_plugin(myplugin BASE 0x91440000)
```
```c
#include "xsdk/plugin.h"
// Точка входа на системном потоке (hardware thread 2).
// ЗАПРЕЩЕНО: newlib (malloc/stdio), float, VMX! (check_plugin.py провалит сборку на FP/VMX.)
void plugin_main(void *module) {
	(void)module;
	xsdk_plugin_log_open("\\Device\\Harddisk0\\Partition1\\myplugin.log");
	xsdk_plugin_log("myplugin loaded");
	// ... возврат выгружает плагин ...
}
```

---

## 7. Справочник подсистем `xsdk` и POSIX

### 7.1. Правила потокобезопасности и статусов
- **Статусы:** kernel-обёртки возвращают `NTSTATUS` (проверять `NT_SUCCESS(st)` из `kernel.h`, логировать `0x%08X`). C/POSIX-вызовы выставляют `errno`. **Внимание:** для wait-функций `NT_SUCCESS` не отличает успех от `STATUS_TIMEOUT`!
- **Только один (drawing) поток:** `gpu.h`, `shader.h`, `present.h`, `splash.h`, `display.h`, `text.h` (внутри нет локов).
- **Любой поток:** `xsdk_gpu_alloc`/`free`, `texture.h`, `xsdk_log_write`, `XamInputGetState`, C/POSIX, `xsdk_xsc_compile`.

### 7.2. Жизненный цикл и `Xbox Home`
- `xsdk_start` открывает лог, настраивает `TZ`, запускает C++ конструкторы (`.init_array`) и вызывает `main(argc, argv)`. `argc` **всегда `1`**, `argv[0]` = имя `.xex`.
- Возврат из `main` / `exit()` запускает `atexit`, закрывает дисплей/GPU и пишет `exit: status <n>`. `assert`/`abort` пишут `exit: signal 6`.
- **Выход через Xbox Home** убивает тайтл **без `exit()`** — буферы `stdio` теряются! Всегда делай `fflush`/`fclose` сразу после записи.
- `xsdk_on_terminate(fn)` (`terminate.h`) — экстренный коллбек при Xbox Home: все потоки тайтла заморожены, хэндлы закрыты, `game:` уже нет, лимит **< 2 с**. Можно использовать **только** сырые kernel-вызовы по device paths (никаких локов, `stdio`, `malloc`, `newlib`).

### 7.3. Дисплей, 4:3 и презентация
- `xsdk_present_open(XSDK_DISPLAY_720P, buffers, interval, &w, &h)` (2–4 буфера). Всегда рисуй под реально возвращённые `w × h` (на чересстрочном выходе ядро может дать `640×480`!).
- На 4:3 (с PR #25) фронт-буфер имеет размер `1280×960` с чёрными полосами; приложение всё равно рисует `1280×720`, а `xsdk_present_begin` уже даёт адрес со смещением 128 строк.
- `xsdk_present_stats` и `xsdk_gpu_stats` считают флипы, `missed` vblanks и `system_frames` (кадры под Guide).

### 7.4. GPU, память, шейдеры, текстуры и resolve
- **Выравнивание в одном блоке `xsdk_gpu_alloc` (64 KiB):** вершины — **4 Б** (stride ≤ 255 dword), индексы — **4 Б** (16-бит до 65535/draw, или 32-бит), текстуры — **4 КБ**, загружаемые из памяти константы — **64 Б** (кратность индекса 4, группами по 4).
- **CPU `malloc`:** выровнен по **16 байт**; для большего — `aligned_alloc`/`posix_memalign`/`memalign`. Вершина кучи возвращает память в ядро кусками по 64 КБ при `free` (если выше нет живых блоков; для крупных независимых буферов используй анонимный `mmap`).
- **После `xsdk_gpu_resolve` заново выставляй:** `xsdk_gpu_set_target`, depth/stencil, blend, шейдеры + их литералы (`xsdk_built_shader_set_literals`), текстуру в слоте 0! *(Float-константы сохраняются.)*
- **Координаты:** глубина `0` (near) → `1` (far), clip space `Y` вверх, UV как в D3D (`v = 0` — верхняя строка текстуры).
- **Шейдеры `xost`:** максимум **64 регистра** на шейдер, циклы **≤ 255 итераций** (в GLSL цикл с uniform-счётчиком запрещён — делай константный для unroll; в HLSL допустим). Нет bitwise, нет `switch` fallthrough; `sin`/`cos` точны только возле `[-π, π]`, `atan` возле `[-1, 1]`, деление отрицательных `int` и `mod(3.0, 3.0)` могут врать. **В `xsc` избегай `length(vec2)`/`dot(vec2)`** (утечка `.zw` через `dp4`).
- **HLSL SM3:** `register(cN)` → float cN, `register(sN)` → slot N, `register(bN)` → bool constant `128 + N`, `register(iN)` → loop constant `16 + N` (PS) / `N` (VS). Ищи имена через `xsdk_shader_constant`.
- **Запись команд:** `xsdk_gpu_command_buffer_create` + `record_begin`/`end` + `execute` (без fence/resolve внутри!).

### 7.5. Текст на экране
- **Быстрый встроенный (`xsdk_text_*`):** X11 `misc-fixed 10×20`, 1188 глифов (ASCII, Latin, Greek, **кириллица**, стрелки, псевдографика), масштаб `1..8`, UTF-8, `scale`-чёткий point sampling, уважает viewport и scissor. Кольцо на 4096 глифов (4×1024; >3072 глифов/кадр может ждать GPU; нельзя в recording/tiled pass).
- **Красивый UI:** Dear ImGui (`imgui-xenon`) **или** свой PNG-атлас (генерация на `PIL + fontTools + numpy` без `freetype`, например `Onest[wght].ttf`, 2× oversampling по X, субпиксельный `adv_q6`, `GPOS`-кернинг).

### 7.6. Потоки, приоритеты, атомики и JIT
- **6 аппаратных потоков:** `xsdk_thread_create_on` / `xsdk_thread_move` / `xsdk_thread_place`. Два нагруженных потока на одном ядре (0/1, 2/3, 4/5) делят его пополам; на разных ядрах — почти 100%.
- **Приоритеты (`-16..16`, default `0`):** ядро клэмпит: `-15..-4 → -3`, `-3..4` как есть, `5..15 → 4`, `-16` и `+16` как есть. Активный поток с `+2` способен забрать 99% своего аппаратного потока (держи воркеры блокирующимися!).
- **Стоимость атомиков:** обычный инкремент **16 нс**, `relaxed` **55 нс**, `acquire`/`release` **70 нс**, `seq_cst` (`std::atomic::operator++`, `__sync_*`) **125 нс**.
- **JIT / генерация кода:** `mmap` с `PROT_EXEC` запрещён (`ENOTSUP`). Объяви секцию `.section .jit,"awx",@nobits`, получи через `xsdk_jit_pool`, после записи вызови **`xsdk_code_flush`** (`__builtin___clear_cache` **не работает**!), передай флаг через release/acquire и на **каждом** потоке-потребителе выполни `__asm__ volatile("isync" : : : "memory")`.

### 7.7. Файлы, сеть, запуск `.xex`, сохранения и XAM
- **Безопасная докачка на FATX:** пиши в `<name>.part` (итоговое имя **≤ 37 символов**), проверяй размер + SHA-256, `fflush` → `fsync` → `fclose` → `rename`. Докачка через `Range: bytes=<have>-` (если сервер вернул `200` вместо `206` — начать сначала).
- **Сокеты:** IPv4 TCP/UDP, `getaddrinfo` (сервисы числами). `SO_ERROR` не поддерживается (ошибка = `EIO`). Дескрипторы сокетов начинаются с **35** (до 232); `select`'овский `fd_set` вмещает только 64 → для fd ≥ 64 используй **`poll`** (до 64 сокетов за раз). `bind(127.0.0.1)` запрещён, но `0.0.0.0` принимает подключения на `127.0.0.1`.
- **Запуск другого `.xex`:** `xsdk_launch(path, data, size)` и `xsdk_launch_data(buf, size)`. Максимум `XSDK_LAUNCH_DATA_MAX_BYTES = 1020` байт (XAM хранит до первого чтения). Для возврата передавай `ExLoadedImageName`.
- **XAM-диалоги и сохранения:** `xsdk_save_mount`/`unmount`, `xsdk_xam_keyboard`, `xsdk_xam_message_box`, `xsdk_xam_signed_in_user`. **Опрашивать раз в кадр с таймаутом `0`**, пока drawing-поток продолжает вызывать `xsdk_present_begin`/`end`! Держи `XsdkSave`/overlapped в памяти до завершения. Если никто не вошёл — используй `XSDK_XAM_USER_NONE`. Путь сохранений: `Content\0000000000000000\<TITLE_ID>\00000001\`.
- **Без флага XEX `INSECURE_SOCKETS` (0x40) сети на консоли нет вообще.** `xsdk` помечает каждый сокет `setsockopt(SOL_SOCKET, 0x5801)`, а XAM разрешает это только приложению с этим системным флагом, иначе `10013` (`WSAEACCES`) → `socket()` = `EACCES` (13). Проверено на реальной консоли (2026-12-22): так не работала сеть у готового релиза; DNS при этом работает. `xsdk` (af594c7) флаг не ставит (в XEX по умолчанию `0x21`). Патч из moonlight360 (`patches/xsdk-system-flags.patch`): в `tools/elf2xex.py` аргумент `--system-flags`, который по OR добавляется к `HEADER_SYSTEM_FLAGS`; в `cmake/xsdk.cmake` параметр `SYSTEM_FLAGS` у `xsdk_add_xex`. **Без патча `SYSTEM_FLAGS` молча игнорируется** — проверяй готовый XEX (§10.1, п. 9). Обходной путь на консоли: `sockpatch = true` в `launch.ini` DashLaunch. Отказ `socket()` отличай от сбоя сервера, иначе пул серверов банит их за проблему консоли. На хосте это воспроизводится `LD_PRELOAD`-заглушкой, возвращающей `EACCES` из `socket(AF_INET, SOCK_STREAM)`.
- **Локализация:** `TZ` подтягивается из XAM автоматически; `xsdk_system_language()`, `xsdk_system_country()`.
- **Сеть сразу после запуска:** `xsdk_net_address` отдаёт `EAGAIN`, пока XAM получает IP. Жди адрес (до ~20 с) в сетевом потоке перед первым запросом, иначе первые запросы падают (а пул серверов зря их банит). Выведено из `xsdk/net.h`, на консоли не замерено.
- **Размер стека pthread по умолчанию** = стек XEX (1 МБ), минимум 16 КБ. Явно задавай ≥ 256 КБ потокам с сетью/FFmpeg.

### 7.8. Матрица портирования C17 / C++23 / POSIX
- **Работает:** `stdio`, `string`, `math`, `malloc`/`aligned_alloc`/`posix_memalign`, `fnmatch`, `time`/`strftime`, `setjmp`, `getenv`/`setenv`, `open`/`openat`/`read`/`pread`/`write`/`pwrite`/`lseek`/`fsync`/`fdatasync`/`stat`/`statvfs`/`opendir`/`readdir`/`mkdir`/`rmdir`/`unlink`/`rename`/`truncate`/`realpath`/`chdir`/`getcwd`, `pthread_create`/`join`/`detach`/`exit`/`mutex`/`cond` (`CLOCK_REALTIME`/`MONOTONIC`)/`rwlock`/`once`/`key`/`sched_yield`, безымянные `sem_*`, анонимный `mmap`/`munmap`/`mprotect`, `clock_gettime`/`gettimeofday`/`nanosleep`/`sleep`, `getentropy`, `uname`, `abort`/`exit`/`atexit`, BSD-сокеты/`poll`/`select`/`getaddrinfo`/`getifaddrs`/`inet_pton`/`inet_ntop`, C++23 (threads, atomics, exceptions, `chrono`, `filesystem`, `format`).
- **Отказывает в рантайме:** file-backed/shared/fixed `mmap` и `PROT_EXEC` (`ENOTSUP`); `pthread_cancel`, `link`, `symlink`, `fcntl` на файле (`ENOSYS`); `chmod` без бита записи на FATX (`EPERM`).
- **Не линкуется:** `fork`/`vfork`/`exec*`/`wait*`, `dlopen`, `dup`/`dup2`/`pipe`/`socketpair`, `readv`/`writev`, `lstat`/`fstatat`/`faccessat`/`mkdirat`/`renameat`, `chown`/`umask`, **`usleep`** *(есть `nanosleep`)*, `clock_nanosleep`/`times`/`alarm`, `sigaction`, `sem_open`, `pthread_kill`/`pthread_sigmask`/`pthread_atfork`/barriers/spinlocks, C11 `thrd_create`, **`sched_setaffinity`** *(есть `xsdk_thread_move`)*, `getuid`/`getppid`, **`gethostbyname`/`getnameinfo`** *(есть `getaddrinfo`)*, **`getrandom`** *(есть `getentropy`)*, `ioctl`.

### 7.9. Видео: H.264 + AAC на CPU (FFmpeg)
- Аппаратного видеодекодера в `xsdk` нет — декодируй на CPU (это уже делают xsdk-проекты `ShmeeMcgee/ShmeesMediaCenter` (MIT), `everythings-gonna-be-alright/moonlight360` (GPL-3.0), `revive360/tube360` (PolyForm Strict: только читать, не переиспользовать)).
- **Апстрим AltiVec-код FFmpeg на Xenon нельзя брать как есть:** по данным moonlight360, в VMX128 нет целочисленных multiply/sum (`vmladduhm`, `vmule*`/`vmulo*`, `vmsum*`, `vsum*`), а `libavcodec/ppc/h264qpel/h264dsp/h264chroma` ими пользуются. Варианты: VMX128-патч moonlight360 (`patches/ffmpeg-xenon-vmx128.patch`, GPL-3.0, под FFmpeg 7.1.5, коммит `2f5e4b9`) + обёртка `scripts/xenon-cc.sh` (переписывает микрокодовые `lha*` в `lhz*`+`extsh`); или сборка с маленьким патчем `ffmpeg-xsdk.patch` из ShmeesMediaCenter (LGPL, FFmpeg 9.0.2).
- Проверено 2026-12-22 (сборка и линковка, без консоли): VMX128-патч ложится на 7.1.5 чисто (на 9.1 — нет); набор `h264,aac` + `mov` + `swresample` + pthreads собирается ~1 мин на 2 CPU, инструкций вне VMX128 и `lha` нет, XEX с ним ~4 МБ. Флаги: `--arch=ppc --cpu=cell --target-os=none --enable-altivec --disable-vsx --disable-power8 --disable-runtime-cpudetect`, `-mcpu=cell -fno-pic -O3`, `-static -nostdlib -T xsdk.ld` + `libxsdk.a`.
- Замеры на консоли из чужих проектов (только декод): ShmeesMediaCenter без AltiVec, 5 потоков — 720p 58.8 fps, 1080p 24.3 fps; tube360 — 720p60 / 1080p30 с 6 frame-потоками и своими VMX-ядрами.
- Раскладка потоков: декодеры на HW 2–5, сеть и аудио на 1, UI на 0 (`-Wl,--wrap=pthread_create` + `xsdk_thread_place`).
- Память: AAC-декодер тянет таблицы `ff_tx_tab_*` — `.bss` около 17 МБ (замер 2026-12-22, `size`); XEX с H.264+AAC ~5 МБ вместе с приложением.
- Лицензия: патч moonlight360 лежит в репозитории под GPL-3.0 → всё приложение под GPL-3.0; копию патча и `xenon-cc.sh` храни в проекте (исходники обязаны идти с бинарником).
- Кадры YUV420P — в три R8-текстуры, перевод в RGB шейдером. В write-combined память пиши 32-битными volatile-записями: 3603 МБ/с против 185 МБ/с у newlib `memcpy` (`xsdk/docs/HARDWARE.md`).
- **Стриминг по сети:** все сокеты делят один пул XAM ~280 КБ на непрочитанные данные (и loopback тоже). Сумму приёмных буферов держи заметно меньше 270 КБ (видео-сокет ~63 КБ), читай их без пауз в отдельный кольцевой буфер.

---

## 8. Библия граблей Xbox 360 (симптом → причина → решение)

| Симптом | Причина | Решение |
|---|---|---|
| Лог резко обрывается при записи вершин/текстур | GCC объединил обычные записи в `std` (64-бит), невыровненный в WC-памяти | Пиши через `volatile uint32_t *` или `memcpy` из `xsdk` |
| GPU рисует старые вершины/текстуры | Не сброшен кэш GPU после записи CPU | Вызывай `xsdk_gpu_invalidate` после каждой записи; не переписывай буфер до прохождения `fence` |
| GPU виснет, `0xC00000B5` (`STATUS_IO_TIMEOUT`) | Частичная запись shader-констант (не группой по 4), битая команда, или затерты PS-константы 252–255 | Всегда используй `xsdk_gpu_set_*_constants`; при `load_*_constants` — кратность 4 и выравнивание 64 Б; не трогай PS 252–255 |
| Быстро кончается GPU-память | Каждый `xsdk_gpu_alloc` берёт минимум **64 KiB** | Выделяй пару крупных блоков и нарезай с нужным выравниванием |
| Assert/мусор при рисовании после `resolve` | `resolve` сбрасывает target, depth, blend, шейдеры и texture slot 0 | Заново выставляй всё после `resolve`; вызывай `xsdk_built_shader_set_literals` после `xsdk_gpu_set_shaders` |
| Первый кадр показывает мусор | `resolve` сначала копирует eDRAM, потом очищает | Начинай отображение/проверки с `frame == 1` |
| Геометрия улетела в `~1.2e7`, сломанное сравнение | 32-битный цвет (`> INT_MAX`) лежит в одном `enum` с размерами → весь `enum` стал `unsigned` | Вынеси цвета в `static const uint32_t` |
| Странные артефакты SDF / 2D-шейдера | `xsc` снижает `length(vec2)`/`dot(vec2)` в `dp4` с утечкой `.zw` | Пиши явную скалярную математику `sqrt(x*x + y*y)` |
| Мыльные 1:1 шрифты/иконки | Пиксельные центры D3D9 | Сдвигай viewport на `(-0.5f, -0.5f)` |
| Тихое падение/зависание при входе в функцию | Переполнение стека (лимит **1 МБ**) | Крупные массивы/структуры — только `static` или `malloc` |
| Краш далеко от места бага в `free()`/`_free_r` | Захват `pthread_mutex_t` после его `free()` | Всегда `pthread_join` потоков **до** `pthread_mutex_destroy` / `free` |
| Консоль виснет при выходе из приложения | Выход произошёл, пока открыт Guide (`xsdk_system_ui_open()`) | Не выходи из `main`, пока открыт Guide |
| Guide или диалог XAM не открывается / виснет | Drawing-поток заблокирован ожиданием диалога | Опрашивай диалоги с таймаутом `0` раз в кадр, продолжая `xsdk_present_begin`/`end` |
| `0xC00000B5` при первом открытии Guide | Guide может задержать кадр до 2.7 с | Ставь `BEGIN_TIMEOUT_MS >= 5000` |
| Цикл со `sleep(1)` работает в 2× медленнее | `sleep` спит до +1 мс дольше | Пейси кадры через `xsdk_present_begin`, анимации по `dt` |
| `remove`/`rename` даёт `EBUSY` (`0xC0000043`) | Файл или папка ещё открыты (`remove_all` на вложенных папках тоже падает) | Закрывай все хэндлы до удаления; удаляй папки изнутри наружу |
| `/data/file.bin` не найден | Путь с `/` идёт в ядро как device path | Используй `data/file.bin` или `game:/data/file.bin` |
| Файл не создаётся на HDD/USB | Имя > 42 символов (лимит FATX) | Ограничь имя ≤ 42 (для `.part` ≤ 37) |
| Потеря настроек при выходе через Xbox Home | `exit()`/`atexit()` не вызываются | Делай `fflush`/`fclose` сразу при сохранении |
| Зависание/краш сети при 2-м потоке | `curl`/`mbedtls`/статические кэши не потокобезопасны | Держи **один** сетевой поток + mutex FIFO-очередь для фоновых запросов |
| Одноразовая фоновая загрузка не запускается повторно | Её отменило действие пользователя (`aborted`), а флаг `*_bg_requested` остался `1` | Сбрасывай `*_bg_requested = 0` при `aborted` и при новом логине |
| Сети нет совсем: в логе `socket: marking it insecure failed: 10013`, `socket()` = 13 | В XEX нет системного флага `INSECURE_SOCKETS` (0x40) | Патч `xsdk` + `SYSTEM_FLAGS 0x40` в `xsdk_add_xex` (§7.7) |
| `undefined reference to 'times'` при линковке FFmpeg | `libavutil/random_seed.o` вызывает `clock()`, а syscall `times` в `xsdk` нет | Реализуй `times()` через `clock_gettime(CLOCK_MONOTONIC)` в тиках `CLOCKS_PER_SEC`. **Не возвращай `-1`:** `clock()` тогда не растёт, а `av_get_random_seed()` крутит цикл, пока он не сдвинется (найдено по коду, 2026-12-22) |
| Хост-тесты на x86 проходят, а на консоли сравнения байтов ведут себя иначе | `char` на PowerPC беззнаковый | Гоняй хост-тесты ещё и с `-funsigned-char`; байты UTF-8 разбирай через `unsigned char` |
| `xenia_scan` находит `mcrf cr1,cr0` в своём коде | GCC переносит результат float-сравнения между полями CR, когда проверка стоит во вложенном цикле | Вынеси условие из внутреннего цикла (на железе `mcrf` работает, это нужно только для Xenia) |
| `-Werror=format-truncation` на кириллице | Кириллица в UTF-8 = 2 байта/символ | Буферы `snprintf` бери с двойным запасом (`48+` Б); строки копируй через `%.*s` |
| Неверные данные из JSON API | ID пришёл числом вместо строки или `result` оказался массивом | Поддерживай строку и число; проверяй `cJSON_IsArray(result)` отдельно |
| Пропуски звука (щелчки) | Нехватка кадров в очереди или 2 потока на одном ядре | Проверяй `xsdk_audio_stats` (`silent`, `fewest_queued`), вынеси feeder на отдельный поток |
| Ошибка `xsdk` GCC 15 на указателе `NULL` | Компилятор собран без `-fno-gcse` | Всегда используй родной `tools/toolchain/build.sh` со `SPECS` |
| Квадратики вместо букв в кастомном шрифте | Глиф отсутствует в `ui_assets.c` | Избегай редких символов (`♥`, `⇧`, `⌫`, `‹`, `›`), рисуй вектором, проверяй скриптом |
| `INPUT_GAMEPAD_*` не найден | Подключили несуществующий `xsdk/input.h` | Подключай `xsdk/kernel.h` (и не удаляй `xsdk/xam.h`) |
| `PTHREAD_MUTEX_INITIALIZER` / 64-bit `__atomic` проблемы | Сборка без `libatomic` / особенности newlib | Используй `pthread_mutex_init`/`destroy`; проверяй наличие 64-bit атомиков на `-mpowerpc64` |
| `curl_multi_wakeup` не работает / сокет-пара запрещена | `curl-xenon/CMake/xsdk.cmake` включает `CURL_DISABLE_SOCKETPAIR` (XAM запрещает bind на `127.0.0.1`) | Не полагайся на `curl_multi_wakeup`; держи один `CURLM*` с `curl_multi_poll(..., 15–20 мс)` и флагом отмены |
| Стриминг `minimp3_ex.h` виснет или обрывается на старте | Без `MP3D_DO_NOT_SCAN` сканирует CBR до EOF; любой `io->read < size` считается EOF; `MINIMP3_IO_SIZE` = `128 КБ` | Передавай `MP3D_SEEK_TO_BYTE \| MP3D_DO_NOT_SCAN`, буферизуй `id3v2_size + 192 КБ`, в `io->read` дочитывай в цикле до `size` (или EOF/abort) |
| Сгенерированный JIT-код крашится | Не вызван `xsdk_code_flush` или `isync` на другом потоке | Вызывай `xsdk_code_flush` (не `__builtin___clear_cache`!) + `isync` на каждом consumer |

---

## 9. Редактирование, UI под ТВ 720p и портирование

### 9.1. Методика правки больших кодовых баз
1. **Сними `sha256sum` базовых файлов** и сделай бэкап до правок.
2. **Не читай гигантские файлы целиком** — ищи якоря через `grep -n` и читай точечные диапазоны.
3. **Разбивай крупные фичи на пакеты:** (1) HTTP/утилиты → (2) API/типы → (3) очередь/воркер и состояние → (4) логика/сабмит → (5) UI и подсказки → (6) обработчики джобов, `init`/`shutdown`, ввод, версия (`main.c` + `CMakeLists.txt`).
4. **Проверяй жизненный цикл состояния:** сброс кэшей при выходе/новом логине, отмена фоновых задач, дубли, `prefetch`, пустые ответы, перекрытие уведомлений.
5. **Обратимость экспериментов:** новые визуальные фичи/анимации прячь за `#ifndef FEATURE_X #define FEATURE_X 1 #endif` и настройкой в меню.

### 9.2. UI/UX под телевизор 720p и геймпад (10-foot UI)
- Безопасные отступы от краёв экрана (overscan на старых ТВ): `~20–32 px`.
- **Читаемость с дивана:** основной текст `14–16 px`, заголовки `21–36 px`, контрастный фокус-индикатор.
- **Удержание vs нажатие (hold vs tap):** перехватывай бит кнопки **до** `handle_input` и маскируй его (`pressed_ui &= ~BIT`); для контекстов, где удержание не нужно (меню, клавиатура, оверлеи, Guide), пропускай нажатие сразу. Прогресс-индикатор показывай с задержкой `~0.16 с`, чтобы не мигал при тапе.
- **Кнопка `BACK`:** не вешай выход из приложения без просьбы пользователя (многие выходят через Nova/Guide).
- **Стики:** `int16_t`, в покое дают шум — всегда ставь мёртвую зону (напр. `±8000..10000`) и автоповтор с задержкой.
- **Вибрация:** обнуляй моторы (`XamInputSetState(i, 0, &zero)`) перед выходом!
- **Измеряй ширину:** любые пиллы, бейджи и ряды подсказок измеряй через `font_measure` до отрисовки (кириллица шире латиницы).
- **Кириллический ввод:** есть ли кириллица в `XamShowKeyboardUI` (flags 0) при нерусском языке консоли, не проверено. Если поиск по-русски важен, сделай свою клавиатуру РУ/EN (проверяется на хосте), а системную оставь на отдельной кнопке для чатпада и USB.

### 9.3. Основы современного визуального дизайна
Применяй эти принципы к любому интерфейсу, а затем адаптируй их под устройство, расстояние просмотра и способ ввода.

- **Сначала иерархия, потом украшения.** На каждом экране должен быть один главный фокус, затем вторичные действия и вспомогательная информация. Задай их размером, весом шрифта, контрастом и положением, а не множеством рамок и эффектов.
- **Используй сетку и ритм.** Выбери базовый шаг отступов (обычно 4 или 8 px) и повторяй его. Выравнивай края карточек, заголовков и контролов; оставляй больше воздуха между смысловыми группами, меньше — внутри группы.
- **Ограничь палитру.** Нейтральная основа + один основной акцент + при необходимости отдельные семантические цвета (ошибка, предупреждение, успех). Акцент резервируй для выбранного состояния и главного действия. Проверяй контраст текста и фона; не передавай смысл одним цветом.
- **Сделай типографику системой.** Используй небольшую шкалу размеров/весов: заголовок, основной текст, вторичная подпись. Не злоупотребляй CAPS, тонкими начертаниями и длинными строками; проверяй кириллицу и реальные подписи, а не только lorem ipsum.
- **Повторяй компоненты предсказуемо.** Кнопки, карточки, поля и бейджи должны иметь одинаковые радиусы, внутренние отступы, состояния и поведение. Сначала задай токены (цвета, шаги, размеры, радиусы), затем собирай из них экраны.
- **Проектируй состояния, а не только идеальный кадр.** Для каждого интерактивного элемента задавай состояния normal, focus/hover, pressed и disabled; для асинхронных экранов — loading, empty, error и retry. Фокус должен быть заметен, а выбранный пункт не должен зависеть только от оттенка.
- **Анимация объясняет изменение.** Используй короткие переходы для фокуса, раскрытия и смены состояния; сохраняй стабильность макета, не анимируй всё подряд и не жертвуй отзывчивостью управления ради эффекта.
- **Проверяй контент в худшем случае.** Подставляй длинные названия, кириллицу, пустые данные и большие числа; проверяй переносы, обрезку, переполнение и безопасную область. Сначала собери простой серый wireframe, затем отшлифуй стиль.
- **Для 10-foot UI приоритеты особые:** читаемость с дивана, крупные фокусируемые цели, ясная навигация геймпадом и заметный focus state важнее мелких деталей и плотности. Сверяйся с ограничениями §9.2 и проверяй кадр в целевом разрешении.

**Не делай:** добавляй градиент/свечение/тень без задачи, смешивай много акцентных цветов, обводи каждую карточку, уплотняй экран ради «больше информации», имитируй кликабельность у статичного текста или оставляй длинные подписи без измерения.

### 9.4. Перегенерация шрифтовых атласов без `freetype`
На `PIL + fontTools + numpy` можно генерировать качественные атласы из вариативного `.ttf` (например `Onest[wght].ttf`): 2× oversampling по оси X, субпиксельный advance (`adv_q6`), извлечение `GPOS`-кернинга (`fontTools.varLib.instancer`). При проверке C-массивов в `ui_assets.c` скриптом всегда делай `.strip().rstrip('uU')` перед `int(..., 0)`.

---

## 10. Проверка без консоли и отличия Xenia Canary

### 10.1. Обязательный чеклист перед выдачей пользователю

1. **Сборка:** 0 ошибок, 0 предупреждений (`-Wall -Wextra -Werror`). Замерить и записать время сборки. `-Werror` поверх флагов тулчейна: `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON` (переопределение `CMAKE_C_FLAGS` стёрло бы их).
2. **Лог `xenia_scan`:** проверить, что нет новых попаданий в коде самого приложения. *(При линковке с `xsdk` + `mbedtls` + `curl` допустимы ~13 штатных записей в библиотечных функциях `multi_wait`, `Curl_conn_*`, `mbedtls_*`, `plan_area`, `xsdk_display_open`, `_dtoa_r`.)*
3. **Глифы и ширина UI:** для всех добавленных строк `missing == []` в каждом используемом стиле шрифта; все подсказки/пиллы помещаются в контейнеры.
4. **Заголовок `XEX2`, Title ID и версия:**
   ```python
   import struct, sys
   data = open(sys.argv[1], 'rb').read()
   magic, flags, pe_off, res, sec_off, opt_cnt = struct.unpack_from('>4sIIIII', data, 0)
   assert magic == b'XEX2', f"bad magic: {magic!r}"
   for i in range(opt_cnt):
       key, val = struct.unpack_from('>II', data, 24 + i * 8)
       if key == 0x00040006:  # Execution info
           media_id, ver, base_ver, tid = struct.unpack_from('>IIII', data, val)
           print(f"OK XEX2 size={len(data)} TitleID=0x{tid:08X} ver=0x{ver:08X}")
   ```
5. **ELF `strings`:** есть новая строка версии и ключевые эндпоинты/логи, нет старой версии.
6. **Архив `.zip`:** `ZIP_DEFLATED` (`compresslevel=9`), внутри `<title>.xex` (+ `cacert.pem` при HTTPS) без вложенных лишних папок; проверить `python3 -m zipfile -l`.
7. **Патч (если создавался):** `patch -p1 --dry-run` на чистой базе без ошибок.
8. **Контрольные суммы и место:** `sha256sum` новых и нетронутых бэкап-файлов + `du -sh /home/user` (`< 128 МБ`).
9. **Сетевое приложение:** в XEX есть `INSECURE_SOCKETS` — запись `0x00030000` (системные флаги, значение прямо в таблице) содержит бит `0x40`. Симулятор на хосте и сборка этого не покажут, а на консоли не будет сети.

### 10.2. Дымовой тест в Xenia Canary (и её отличия от железа)

Запуск на Windows: `xenia_canary.exe C:\path\title.xex` (для readback-тестов: `--readback_resolve=full --async_shader_compilation=false`). Лог тайтла: `cache\<title>.log`, `DbgPrint`: `xenia.log`.

**Xenia — только smoke-check!** Главные отличия от реальной Xbox 360:
- Нет контроллера дисплея → `xsdk_splash_show` и `xsdk_present_open` падают с **`0xC00000BB`**.
- Молча пропускает нереализованные инструкции PPC (их перечисляет `xenia_scan`; в частности, `curl_multi` `multi_wait` / `Curl_conn_*` на GCC 15.3 дают `mcrf cr1,cr0`, поэтому стриминг `curl_multi` проверяй на реальном железе).
- Таймер **50 MHz** вместо **49.875 MHz**.
- Каждый поток идёт на отдельный хостовый поток (нет конкуренции на одном ядре).
- Не проверяет выравнивание `float` (`lfs`/`lfd`) и share access файлов (открытые файлы удаляются, `rename` ничего не делает).
- DNS — заглушка (`getaddrinfo` не резолвит имена).
- Регистры GPU не тикают; циклы в шейдерах идут попиксельно (другие деривативы/LOD).
- `MmQueryStatistics` возвращает приблизительные числа.

### 10.3. Хост-симулятор вместо консоли

Если приложение не обращается к `xsdk` напрямую, а идёт через свои слои (рисование, ввод, звук, потоки), то рядом с консольными бэкендами пишутся хостовые. Проверено на медиаклиенте (2026-12-22):
- программный рендер в память → снимки PPM/PNG, которые агент смотрит глазами;
- сценарий нажатий (`wait`, `press A 3`, `shot имя`) проходит весь UI, сеть и декодирование настоящими серверами;
- тот же код под `-fsanitize=address,undefined -funsigned-char`.

Не проверяет: GPU-бэкенд, big-endian, производительность, раскладку потоков.

---

## 11. Отладка на железе, деплой, Aurora и Nova

### 11.1. Деплой по FTP и чтение лога
```bash
# Загрузка на консоль
curl -T mytitle.xex --ftp-create-dirs ftp://<console>/Hdd1/Homebrew/mytitle/ --user xboxftp:xboxftp
# Чтение лога (можно прямо во время работы приложения!)
curl ftp://<console>/Hdd1/Homebrew/mytitle/mytitle.log --user xboxftp:xboxftp
```
- **Живой лог по сети (UDP, не тормозит приложение):** положи `net_log.txt` рядом с `.xex` с содержимым `<PC_IP> 7371` и запусти на ПК `python3 tools/net_log.py --out net_log`. Стоимость: ~0.3 мс файл + ~0.13 мс сеть.
- **`DbgPrint`:** файл `dbgprint.txt` рядом с `.xex` или `xsdk_log_set_dbgprint(true)`. Стоит **3–7 мс на строку** — не используй в горячем цикле!
- **Чтение `<title>.log`:** `PASS:`/`FAIL:` + `checks:`, ошибки с `0x%08X`, финальная строка `exit: status <n>`. **Обрыв до `exit:` = зависание или краш.**

### 11.2. Aurora, Nova и публикация
- **Скриншоты Nova:** `<Aurora>\Plugins\UserData\<TITLE_ID>\Screenshots\` (8-значный hex, например `594D0360`).
- **Поле `Synopsis` в Aurora (проверено на реальной консоли):**
  - Отображается ровно **8 строк**, дальше обрезается с `...`.
  - В строку влезает ~65 латинских / **~54–58 кириллических символов** (пропорциональный шрифт).
  - Надёжный лимит: **~410–420 символов** всего (с учётом переносов), обычный текст без экзотических спецсимволов.
- **Обложка Aurora / XboxUnity (full wrap):** **`900×600`** (PNG/JPG).
- **Публикация в Homebrew App Store:** оформить PR в `xenosworks/homebrew-app-catalogue` с релизным `.zip` / метаданными и SHA-256.
- **Уведомления о лицензиях при раздаче XEX:** `libxsdk.a` содержит код libxenon и Xenia (BSD-3): бинарник обязан нести их тексты — раздел «In every title built with xsdk» из `xsdk/THIRD_PARTY_NOTICES.md`. Туда же — `COPYING.NEWLIB` из исходников newlib.

### 11.3. Формат отчёта пользователю после сборки
1. Статус тулчейна и точное время сборки.
2. Короткий список изменений по делу.
3. Пути, размеры и SHA-256 отданных файлов (открыть главный `.zip` в просмотрщике).
4. Что не удалось проверить в песочнице (напр. HTTP 451, отсутствие консоли).
5. **Конкретный чеклист теста на Xbox 360:** какие кнопки нажать и какие именно строки прислать из `<title>.log` при успехе/ошибке.

---

## 12. Журнал изменений

- **2026-12-22 (v3.0):** Новый §4 «Быстрая разработка: кэш, инкремент, хост-петля, релиз» — три скорости (35 мин окружение / 3 мин библиотека / секунды приложение), топология общего кэша `$ROOT` для нескольких проектов, маркеры готовности вместо stamp-файлов, префлайт за 0,1 с, создание проекта на готовом тулчейне, идемпотентный `tools/build.sh` с замерами (0,18 с пустой прогон / 3,4 с правка файла / 7,4 с каталог сборки «с нуля», воспроизводимый sha256 XEX), хост-петля по соглашению `*_xsdk.c` / `*_host.c` / общая логика, зависимости по маркерам с пиннингом версий и SHA-256 патчей, мультипроектность и версии SDK, релиз-конвейер (версия в двух местах → `check_xex` 0x61 → два детерминированных zip → хеши), дерево диагностики «почему сборка идёт 40 минут», 10 запретов и готовые промпты для другой нейросети. Остальные разделы перенумерованы (прежние 4–11 → 5–12), ссылки §N пересчитаны.
- **2026-12-22 (v2.6):** Субтитры YouTube на 360: список дорожек даёт Invidious (`videos/{id}` → `captions[]`), а текст — только публичные серверы TypeType (`GET /api/subtitles/youtube/<id>?language=<tag>&variant=manual|auto`, `text/vtt`; ошибки `subtitle_track_not_found` 404, `subtitle_upstream_throttled` 429, автоперевод `tlang` всегда 429); через Invidious текст не идёт — `200` с HTML «Sorry…», поэтому проверять тело на `-->`, а не статус. Разбор VTT: вырезать `<c>`/inline-таймкоды и сущности, из перекрывающихся авто-реплик показывать последнюю начавшуюся, брать 2 последние строки. Главы — эвристика по описанию (`00:00`, `1:23:45`, `(12:30)` в начале строки, ≥2 по возрастанию). UI: когда все кнопки геймпада заняты, меню плеера удобно вешать на BACK, а свободными ↑/↓ — переход по главам; перед добавлением строк проверять атлас шрифта (CJK/арабского в Onest-подмножестве нет — дорожка придёт, а показать нечего).
- **2026-12-22 (v2.5):** Сеть на консоли требует флага XEX `INSECURE_SOCKETS` 0x40 (симптом 10013 с реальной консоли; исправление по moonlight360, на консоли пока не подтверждено): §7.7, §8, §6.2, §10.1 п. 9.
- **2026-12-22 (v2.4):** Исправлена заглушка `times` (`-1` подвешивает `av_get_random_seed()`); беззнаковый `char` и `mcrf` в §8; ожидание IP и стек pthread в §7.7; память и лицензия FFmpeg в §7.9; ввод кириллицы в §9.2; хост-симулятор (§10.3); уведомления о лицензиях `libxsdk.a`/newlib (§11.2).
- **2026-12-22 (v2.3):** Новый §7.9 «Видео: H.264 + AAC на CPU (FFmpeg)»: VMX128-ограничения апстрим-AltiVec, FFmpeg 7.1.5 + патч moonlight360 (проверены сборка и линковка), замеры декода из других проектов, загрузка кадров, пул XAM при стриминге; заглушка `times` в §8; фактические тайминги тулчейна (35 мин) в §5.4.
- **2026-12-15 (v2.2):** Добавлены общие практические принципы современного UI: иерархия, сетка/ритм, сдержанная палитра, типографическая шкала, повторяемые компоненты и состояния, осмысленная анимация, проверка длинного контента; сохранены отдельные приоритеты 10-foot Xbox UI.
- **2026-12-18 (v2.1):** Уточнены детали по опыту сборки `ym360 0.1.12.6` (стриминг `curl_multi` + плейлисты): `SO_RCVBUF = 255 КБ` пул XAM гарантирует только для одного сокета одновременно; `curl-xenon` собирается с `CURL_DISABLE_SOCKETPAIR` (использовать `curl_multi_poll` с коротким таймаутом вместо `curl_multi_wakeup`); ловушки стриминга `minimp3_ex.h` (`MP3D_DO_NOT_SCAN`, `MINIMP3_IO_SIZE = 128 КБ`, `io->read < size` = EOF); `multi_wait` из `curl_multi` на GCC 15.3 генерирует `mcrf cr1,cr0` (пропускается в Xenia, проверять на консоли); хостовую проверку перед кросс-компиляцией лучше гонять с `-O2 -c -Wall -Wextra -Werror` (один `-fsyntax-only` без `-O2` не включает `-Wformat-truncation`).
- **2026-12-17 (v2.0):** Переработано в полный универсальный справочник-учебник для ИИ на основе официальной документации `xenosworks/xsdk` (`GUIDE.md`, `PITFALLS.md`, `GETTING_STARTED.md`, `tools/toolchain/build.sh`, `cmake/xsdk.cmake`, `tools/build_shaders.py`, сэмплов) и боевого опыта разработки. Исправлены неточности v1.0: `glslang` нужен для **всех** шейдеров (не только HLSL; для HLSL обязателен `glslang-xenon` с `ENABLE_OPT=ON`), сборка тулчейна переведена на пропатченный родной `tools/toolchain/build.sh` (со всеми 3 патчами и `SPECS`, включая `-fno-gcse`). Добавлены: карта всей экосистемы `xenosworks`, 19 заголовков `xsdk`, полная таблица железа, готовые шаблоны (`CMakeLists.txt`, `main.c`, SDF GLSL, вершины, аудио-фидер, `XsdkNetworkLimits` + Hinnant UTC, системный плагин), матрица POSIX/C++23, сводная таблица 29 граблей, `net_log.txt`, FATX 42 символа, ChaCha20 vs AES-GCM, баг `length(vec2)` → `dp4` в `xsc`, и полный список отличий Xenia.
- **2026-12-17 (v1.0):** Первоначальная версия по опыту разработки `ym360` (`0.1.12.0` → `0.1.12.5`) в Arena.ai.
