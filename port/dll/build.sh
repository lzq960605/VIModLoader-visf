. "$VP/port/rt/build.sh"
DLL_MOD=${DLL_MOD:--}
if [ "$DLL_MOD" = - ]; then DLL_MOD=$OUT/ninguno; mkdir -p "$DLL_MOD/mods"; fi
case "$DLL_MOD" in /*) ;; *) DLL_MOD=$VP/$DLL_MOD;; esac
[ -d "$DLL_MOD/mods" ] || { echo "no hay $DLL_MOD/mods"; exit 1; }
python3 "$VP/tools/filespak.py" "$DLL_MOD" "$OUT/dll" "$OUT/files.pak"
python3 "$VP/tools/bundle.py" "$OUT/bundle.bin" "" "$OUT/dll"
DLL_ROOM=$(python3 "$VP/tools/dllroom.py" "$OUT/dll/mods" "$OUT/dll/plugins" "$OUT"/dll/packages/*/plugins)

  port_cc "$VP/port/dll/pages.cpp" p_pages
  for f in base raster font picture; do
    far_cc "$VP/port/web/$f.cpp" "w_$f" -Wall -Wextra -O2
  done
port_cc "$VP/port/dll/loose_files.cpp" p_loose_files -I"$VP/host/core"
port_cc "$VP/port/dll/originals.cpp" p_originals -I"$VP/host/core"
port_cc "$VP/port/dll/sheet_search.cpp" p_sheet_search -I"$VP/host/core"
for k in 400:selawik/selawk 600:selawik/selawksb 700:selawik/selawkb narrow:barlowcondensed/BarlowCondensed-SemiBold poster:anton/Anton-Regular; do
  printf '    .section .lrodata.letters,"al",@progbits\n    .globl vp_letters_%s\n    .hidden vp_letters_%s\n    .balign 16\nvp_letters_%s:\n    .incbin "%s"\n' ${k%%:*} ${k%%:*} ${k%%:*} "$VP/ref/${k#*:}.ttf"
done > "$OUT/letters.S"
$CLANG --target=x86_64-unknown-freebsd -c "$OUT/letters.S" -o "$P/p_letters.o"

PORT_FLAGS="$(echo "$PORT_FLAGS" | sed 's/x86_64-sie-ps5/x86_64-unknown-freebsd/; s/-fvisibility-nodllstorageclass=hidden//') \
 -msse4.1 -fshort-wchar -fdeclspec -I$VP/port/win32 -I$VP/port/pe -I$GAME -Wall -Wextra -DVP_DLL_ROOM=$DLL_ROOM"
for f in "$VP"/port/pe/*.cpp; do
  case "$f" in */._*) continue;; esac
  quick=; case "$f" in */win_gdiplus.cpp) quick=-O2;; esac
  port_cc "$f" "pe_$(basename "${f%.cpp}")" -fno-builtin-malloc $quick
done
port_cc "$VP/port/win32/win32.cpp" p_win32 -fno-builtin
port_cc "$VP/port/win32/pcimage.cpp" p_pcimage
wait
$CLANG --target=x86_64-unknown-freebsd -c "$VP/port/pe/except_x64.S" -o "$P/pe_except_x64.o"
port_finish
