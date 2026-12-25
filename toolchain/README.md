# Готовый тулчейн владельца

В полном Windows10-архиве рядом с этим файлом лежит
`xsdk-toolchain.tar.zst` — **исходный файл без изменений**, 88,661,873 bytes.
В Git он намеренно не добавлен. В рабочей среде оригинал сохранён как
`/home/user/toolchain/xsdk-toolchain.tar.zst`; `tools/toolchain.py` понимает
и локальный `toolchain/`, и этот прежний соседний каталог.

SHA-256: `bb2fdd0096559b4d0cd03c89fc5b62c4e12a1c28ccf2b8743fc73fbe3c465ea8`.
Хост — Linux x86_64, target — PowerPC Xbox 360, GCC 15.3.0.
Есть готовые libxsdk.a, glslang, libxsc.so и stamp. FFmpeg не нужен игре.

Windows: `SETUP_WINDOWS10.cmd`, затем `BUILD_XBOX.cmd`.
Linux: `bash tools/build.sh`; если кэш отсутствует, готовый архив автоматически
проверяется и безопасно распаковывается в `/var/tmp/xbuild`, **не собирается**.

Не редактируйте manifest, чтобы скрыть ошибку неполного скачивания. При намеренной
замене SDK другой версией нужно отдельно проверить совместимость и обновить
manifest/tests/documentation. Не удаляйте существующий SDK ради обычной сборки.

Включённый оригинальный архив предоставлен самим владельцем проекта и возвращён
ему для локальной разработки. Для публичного распространения отдельного GCC/
binutils/newlib toolchain необходимо соблюсти их лицензии и требования к
соответствующим исходникам. Исходные версии/download URLs указаны в
`xsdk/tools/toolchain/build.sh` внутри архива; XSDK MIT notice — в `licenses/`.
