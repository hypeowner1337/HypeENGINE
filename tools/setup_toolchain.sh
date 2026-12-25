#!/bin/bash
# One-time toolchain setup for panelka (xenosworks/xsdk, C-only, PR #25), following
# docs/xsdk-incremental-build.md (the yt360 skill). Everything goes to
# ROOT=${ROOT:-/var/tmp/xbuild} OUTSIDE the workspace snapshot:
#   $ROOT/xsdk/build/libxsdk.a, $ROOT/xsdk-gcc/bin/powerpc-xsdk-elf-gcc,
#   $ROOT/xsdk-gcc/bin/glslang, $ROOT/work/build/gcc.done
# Idempotent: every stage is skipped when its marker exists. NEVER re-run this
# "just in case" -- check tools/preflight.sh first. Full build takes ~25-40 min
# on 2 cores; later app builds take seconds (tools/build.sh).
set -euo pipefail
ROOT="${ROOT:-/var/tmp/xbuild}"
XSDK="$ROOT/xsdk"
PREFIX="$ROOT/xsdk-gcc"
WORK="$ROOT/work"
export PATH="$ROOT/depsroot/usr/bin:$PATH"

step() { echo "== $1 ($(date +%H:%M:%S))"; }

# --- 0. Host headers for building cross-gcc (libmpc/libmpfr/gmp), without sudo.
# apt lists are empty in this sandbox, so use a private apt state under $ROOT.
if [ ! -f "$ROOT/depsroot/usr/include/mpc.h" ]; then
  step "host dev headers (libmpc/libmpfr/gmp, bison, flex) -> $ROOT/depsroot"
  mkdir -p "$ROOT/apt/lists/partial" "$ROOT/apt/cache/archives/partial" "$ROOT/debs" "$ROOT/depsroot"
  APTOPTS="-o Dir::State::lists=$ROOT/apt/lists -o Dir::Cache=$ROOT/apt/cache -o Dir::State::status=/var/lib/dpkg/status"
  apt-get $APTOPTS update >/dev/null 2>&1 || true
  (cd "$ROOT/debs" && apt-get $APTOPTS download libmpc-dev libmpfr-dev libgmp-dev bison flex)
  for d in "$ROOT"/debs/*.deb; do dpkg-deb -x "$d" "$ROOT/depsroot"; done
fi
# A texinfo from somewhere in debs/ puts a broken makeinfo on PATH (missing perl
# Text::Unidecode) and gcc's doc stage dies; removing it makes gcc's "missing"
# wrapper exit 127. So: replace makeinfo with a fake that just creates the -o
# output empty. Cross-gcc docs are never used.
rm -f "$ROOT/depsroot/usr/bin/texi2any" "$ROOT/depsroot/usr/bin/texindex"
cat > "$ROOT/depsroot/usr/bin/makeinfo" <<'FAKEEOF'
#!/bin/sh
for a in "$@"; do
  if [ "$a" = "--version" ]; then echo "makeinfo (GNU texinfo) 7.1"; exit 0; fi
done
out=""; prev=""
for a in "$@"; do
  if [ "$prev" = "-o" ]; then out="$a"; fi
  prev="$a"
done
[ -n "$out" ] && : > "$out"
exit 0
FAKEEOF
chmod +x "$ROOT/depsroot/usr/bin/makeinfo"
export CPPFLAGS="-I$ROOT/depsroot/usr/include -I$ROOT/depsroot/usr/include/x86_64-linux-gnu"
export LDFLAGS="-L$ROOT/depsroot/usr/lib/x86_64-linux-gnu"

# --- 1. xsdk checkout at PR #25 (C-only branch used by yt360).
if [ ! -d "$XSDK/.git" ]; then
  step "clone xsdk"
  git clone --depth 1 https://github.com/xenosworks/xsdk.git "$XSDK"
  git -C "$XSDK" fetch -q origin pull/25/head:pr25 || true
fi
git -C "$XSDK" checkout -q pr25 2>/dev/null || git -C "$XSDK" checkout -q origin/pr25 || true
# C-only patches (idempotent): cross-gcc without C++/libstdc++ (our title is C17,
# libxsdk sources are all C), and drop -lstdc++ from the link lines.
grep -q -- '--enable-languages=c,c++' "$XSDK/tools/toolchain/build.sh" &&
  sed -i 's/--enable-languages=c,c++/--enable-languages=c/' "$XSDK/tools/toolchain/build.sh" || true
sed -i 's/-lstdc++ //' "$XSDK/Makefile" || true
sed -i 's/ -lstdc++//g' "$XSDK/cmake/xsdk.cmake" || true

# --- 2. Cross toolchain (gcc/binutils/newlib): the long one, stamp-guarded inside.
if [ ! -x "$PREFIX/bin/powerpc-xsdk-elf-gcc" ]; then
  step "cross toolchain powerpc-xsdk-elf-gcc (long! ~25-40 min on 2 cores)"
  # Host-side flags only (the console's libraries keep their own): with the
  # default -g, one GCC source file takes ~650 MB and two at once run a 2 GB
  # sandbox without swap out of memory.
  CFLAGS="-O1" CXXFLAGS="-O1" PREFIX="$PREFIX" WORK="$WORK" JOBS="${JOBS:-$(nproc)}" \
    bash "$XSDK/tools/toolchain/build.sh"
else
  step "cross toolchain: already built"
fi

# --- 3. glslang-xenon (host), copied beside the cross gcc as xsdk's CMake expects.
if [ ! -x "$PREFIX/bin/glslang" ]; then
  step "glslang-xenon (host shader compiler, ~2 min)"
  GL="$ROOT/glslang-xenon"
  [ -d "$GL/.git" ] || git clone -q --depth 1 --branch xenon https://github.com/xenosworks/glslang-xenon.git "$GL"
  (cd "$GL" && python3 update_glslang_sources.py >/dev/null)
  cmake -S "$GL" -B "$GL/build" -DCMAKE_BUILD_TYPE=Release -DENABLE_OPT=ON \
        -DSPIRV_SKIP_EXECUTABLES=ON -DGSLANG_TESTS=OFF >/dev/null
  cmake --build "$GL/build" -j"$(nproc)"
  cp "$GL/build/StandAlone/glslang" "$PREFIX/bin/glslang"
else
  step "glslang: already built"
fi

# --- 4. libxsdk.a
if [ ! -f "$XSDK/build/libxsdk.a" ]; then
  step "libxsdk.a"
  make -C "$XSDK" -j"$(nproc)" build/libxsdk.a TOOLCHAIN="$PREFIX/bin/powerpc-xsdk-elf-"
else
  step "libxsdk.a: already built"
fi
# Host shader compiler: xsdk_add_shaders depends on it. (Full `make` in xsdk
# would also build the C++ tests, which our C-only toolchain cannot.)
if [ ! -f "$XSDK/build/host/libxsc.so" ]; then
  step "host libxsc.so (shader compiler)"
  make -C "$XSDK" -j"$(nproc)" build/host/libxsc.so TOOLCHAIN="$PREFIX/bin/powerpc-xsdk-elf-"
else
  step "host libxsc.so: already built"
fi

step "done"
bash "$(dirname "$0")/preflight.sh" || true
