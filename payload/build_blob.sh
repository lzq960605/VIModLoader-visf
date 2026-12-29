#!/bin/sh
set -eu
VP=$(cd "$(dirname "$0")/.." && pwd)
LLVM=${LLVM:-$(brew --prefix llvm@18 2>/dev/null || echo /usr/lib/llvm-18)/bin}
CLANG=${CLANG:-$LLVM/clang}
MOD=${1:-$VP/mods/template/src/plugin.cpp}
[ -z "${PORT:-}" ] || MOD=$VP/port/$PORT/entry.cpp
MOD=$(cd "$(dirname "$MOD")" && pwd)/$(basename "$MOD")
LD=${LD:-$LLVM/ld.lld}
OUT=${TMPDIR:-/tmp}/viceport-blob
GAME=${VP_GAME_DIR:-$(python3 "$VP/tools/juego.py" dir)}
[ -f "$GAME/host_natives.h" ] || { echo "faltan las cabeceras de $(basename "$GAME")"; exit 1; }
rm -rf "$OUT"; mkdir -p "$OUT"; [ -n "${VP_GAME_DIR:-}" ] || rm -f "$VP/payload/host.bin"

FLAGS="--target=x86_64-unknown-freebsd -std=c++17 -O2 -fPIC -fvisibility=hidden -ffreestanding -fno-omit-frame-pointer \
 -ffile-prefix-map=$VP/= -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fdeclspec -DVP_PS5 -Wno-ignored-attributes \
 -DVP_MOD_SOURCE=\"$MOD\" -I$VP/payload/blob/inc -I$VP/payload/blob -I$VP/port/rt -I$VP/host/core -I$VP/host/ui -I$GAME/template/ps5 -I$GAME -I$VP/game/common -I$VP/mods/template/SDK/inc -I$VP/tools/shim"

[ -z "${PORT:-}" ] || FLAGS="$FLAGS -DVP_STACKS_OUTSIDE -DVP_HAS_WIN32"
for f in "$VP"/host/core/*.cpp "$VP"/host/ui/*.cpp "$VP"/payload/blob/*.cpp; do
  case "$f" in *test*|*lock_scan*) continue;; esac
  $CLANG $FLAGS -c "$f" -o "$OUT/$(basename "${f%.cpp}").o"
done
$CLANG --target=x86_64-unknown-freebsd -c "$VP/host/core/native_call_x64.S" -o "$OUT/native_call_x64.o"
$CLANG --target=x86_64-unknown-freebsd -c "$VP/host/core/fiber_x64.S" -o "$OUT/fiber_x64.o"
$CLANG --target=x86_64-unknown-freebsd -c "$VP/payload/blob/stub.S" -o "$OUT/stub.o"

PORT_LIBS=
if [ -n "${PORT:-}" ]; then
  . "$VP/port/$PORT/build.sh"
  rm -f "$OUT/shim.o"
fi

OBJS="$(ls "$OUT"/*.o "$OUT"/port/*.o 2>/dev/null | grep -v '/all[.]o$') $(ls "$OUT"/port/far/*.o 2>/dev/null || true) $PORT_LIBS"
$LD -r $OBJS -o "$OUT/all.o"
NM=${NM:-$LLVM/llvm-nm}
miss=$("$NM" -u "$OUT/all.o" | awk '{print $2}' | grep -v '^$' | grep -v '^__init_array' | grep -v '^__bss_start' | grep -v '^__rel[ar]_' | grep -v '^_end' | grep -v '^_GLOBAL_OFFSET_TABLE_$' || true)
if [ -n "$miss" ]; then echo "SIN RESOLVER:"; echo "$miss"; exit 1; fi

LINK="-m elf_x86_64 -pie --no-dynamic-linker --pack-dyn-relocs=relr -z norelro -z text --apply-dynamic-relocs \
 --no-dependent-libraries --emit-relocs --gc-sections --orphan-handling=error -e vp_frame_stub -T $VP/payload/blob/blob.ld"
$LD $LINK -o "$OUT/host.elf" $OBJS
python3 "$VP/tools/farlink.py" "$OUT/host.elf" "$OUT/host.bin" "$OUT/files.pak"

if "$NM" "$OUT/host.elf" | grep -q lock_scan; then echo "lock_scan enlazado en el blob"; exit 1; fi

READELF=${READELF:-$LLVM/llvm-readelf}
raras=$("$READELF" --dyn-relocations -W "$OUT/host.elf" | grep 'R_X86_64_' | grep -v 'R_X86_64_RELATIVE' || true)
if [ -n "$raras" ]; then echo "RELOCACIONES NO SOPORTADAS:"; echo "$raras"; exit 1; fi

[ -z "${VP_GAME_DIR:-}" ] || exit 0
if [ -n "${MOVER:-}" ]; then
  for n in 1 2; do
    python3 "$VP/tools/mover.py" cabeceras "$OUT/juego$n" $n
  done
  for n in 1 2; do
    mkdir -p "$OUT/corrida$n"
    MOVER= VP_GAME_DIR="$OUT/juego$n" TMPDIR="$OUT/corrida$n" sh "$0" "$@" > "$OUT/corrida$n.txt" 2>&1 & eval "p$n=$!"
  done
  wait $p1 && wait $p2 || { cat "$OUT"/corrida*.txt; exit 1; }
  python3 "$VP/tools/mover.py" sitios "$OUT/host.bin" "$OUT/corrida1/viceport-blob/host.bin" "$OUT/corrida2/viceport-blob/host.bin"
fi

[ "$(head -c 4 "$OUT/host.bin")" = VHST ] || { echo "host.bin sin cabecera VHST"; exit 1; }
cp "$OUT/host.bin" "$VP/payload/host.bin"
ls -l "$VP/payload/host.bin"
