# Повтор проверки hotfix 0.5.1

Это QA, не обязательные действия для установки готового hotfix.
PMAP пользователя не включён в архив и **не должен использоваться как output**.
Все примеры выводят временные результаты в новый `$QA`, не в `levels/`.

## Portable suite

```bash
SHOTS=0 bash tools/host/build.sh
/var/tmp/xbuild/hostbuild/hotfix-tests
OUT=/var/tmp/xbuild/panelka-051-asan SHOTS=0 \
 EXTRA_CFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -funsigned-char -fno-pie -no-pie -O1' \
 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
 bash tools/host/build.sh
```

32 synthetic checks не требуют Dust2. Чтобы повторить отрицательный контроль,
соберите тот же `tests/hotfix_tests.c` с core из0.5.0: ожидаются8PASS/24FAIL.
Нельзя выдавать этот ожидаемый fail за результат новых исходников.

## Отдельно доставленная Dust2 — только read-only load

`$MAP` — путь к прежнему `de_dust2_cs16.pmap` с SHA256
`e735d17005948c69f03b9735f4abf2500c19dff3404343bf57eceebcdd79f07a`.
Core library: `$CORE=/var/tmp/xbuild/hostbuild/libpanelka_core.a`.
Создайте новый отдельный `$QA`, например `mktemp -d`.

```bash
cc -std=gnu17 -O2 -Isrc docs/verification/0.5.1/harness/dust2_check.c \
 "$CORE" -lm -o "$QA/dust2-check"
"$QA/dust2-check" "$MAP"           # точный вход при30/60/120Гц
cc -std=gnu17 -O2 -Isrc docs/verification/0.5.1/harness/map_walk.c \
 "$CORE" -lm -o "$QA/map-walk"
"$QA/map-walk" "$MAP" grid "$QA/final-grid.csv"
"$QA/dust2-check" "$MAP" "$QA/final-grid.csv"
for route in docs/verification/0.5.1/harness/routes/*.route; do
 "$QA/map-walk" "$MAP" walk "$route"
done
```

Sweep выбирает x[-56,-32], z[-55,10], y[-2,3.3], каждый второй XZ sample,
8направлений,30Гц,до90кадров на trajectory. Старт должен осесть на опору.
Горизонтальный ход сравнивается с bound от исходной скорости/ground speed5.4/
air acceleration9. Падения/respawn при свободном движении с краёв — отдельная
категория; это не0deaths full-map route test. До/после использована одна и та же
свежая сетка финального PMAP, не prefinal сетка из предыдущей сессии.
`T-tunnels-B.route` **обходит upper tunnels**; точный repro проверяется отдельно.

Для ULP trace с печатью пола №235/334:
```bash
cc -std=gnu17 -O2 -Isrc docs/verification/0.5.1/harness/trace_tunnel.c \
 "$CORE" -lm -o "$QA/trace"
"$QA/trace" "$MAP"
```

## Render seam

`render_fixture.c` создаёт **новый синтетический тест**, не восстанавливает и
не меняет пользовательскую карту. Он отказывается заменять существующий output.

```bash
cc -std=gnu17 -O2 -Isrc docs/verification/0.5.1/harness/render_fixture.c \
 "$CORE" -lm -o "$QA/render-fixture"
"$QA/render-fixture" "$QA/new-seam-fixture.pmap"
/var/tmp/xbuild/hostbuild/panelka-host --map "$QA/new-seam-fixture.pmap" \
 shoot "$QA/seam.ppm" 6.4 0 2.2 0 0 0 0 0
```

Повтор с host0.5.0 показывает вертикальную щель в середине стены;0.5.1 закрывает
её без изменения fixture. Pillow может конвертировать PPM вPNG. Сохранённые
shots в соседней папке — host-rendered, не Xbox screenshots.
12 embedded-original comparisons проверяли старый host0.5.0 против нового0.5.1,
**не** embedded-vs-authored-PMAP equality, которая намеренно перестала быть целью.

## Windows / GUI

`tools/build_editor.sh` использует существующий MinGW; `hotfix-tests.exe` и все
прежние portable suites затем исполнялись через Wine10. `dust2_check.c` также
собран с Windows core и прошёл точный repro при трёх частотах.
GUI harness/предусловия — [0.5.0/harness](../../0.5.0/harness/README.md), он не менялся.
Для этого run создан новый fixture root `/var/tmp/panelka-051-gui` с копиями
GUI-start и двух PNG; запущен именно новый `release/PanelkaEditor.exe`.
50+28 recorded checks, включая repeated Save-exists checks — не hardware acceptance.

## Проверка overlay ZIP

```bash
python3 docs/verification/0.5.1/harness/verify_overlay.py \
 /path/PANELKA-0.5.1-hotfix-over-0.5.0.zip /path/PANELKA-0.5.0.zip \
 --build --report /path/PANELKA-0.5.1-hotfix-VERIFY.txt
```

CRC / safe paths / every-file SHA / matching binaries / no data or settings /
наложение на реальную копию базового ZIP плюс user-data sentinels.
`--build` собирает только native application/tests в disposable copy и выполняет
9CTests. SDK не извлекается/не собирается. Проверка не запускает XEX.
Отчёт внешне от ZIP, чтобы не делать circular archive checksum.
