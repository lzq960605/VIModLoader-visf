SDK=${PS5_PAYLOAD_SDK:-$VP/../ps5-payload-sdk}; P=$OUT/port
mkdir -p "$P"
PORT_FLAGS="--target=x86_64-sie-ps5 -std=c++17 -Os -fPIC -fvisibility=hidden -fvisibility-nodllstorageclass=hidden \
 -ffile-prefix-map=$VP/= -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fno-omit-frame-pointer -mno-sse4a \
 -ffunction-sections -fdata-sections -nostdinc++ -isystem $SDK/target/include/c++/v1 -isystem $SDK/target/include \
 -I$VP/port/rt"
PORT_WANT=

port_cc() {
  src=$1; obj=$2; shift 2
  PORT_WANT="$PORT_WANT $obj"
  $CLANG $PORT_FLAGS "$@" -c "$src" -o "$P/$obj.o" &
}

FAR_FLAGS="-mcmodel=medium -mlarge-data-threshold=0 -fno-asynchronous-unwind-tables -fno-unwind-tables"
FAR_NAMES=$(for n in 1.1 1.16 1.32 2.2 2.16 2.32 4.4 4.16 4.32; do printf ' --rename-section .rodata.str%s=.lrodata.str%s' $n $n; done)
far_cc() {
  src=$1; obj=$2; shift 2
  PORT_WANT="$PORT_WANT far/$obj"; mkdir -p "$P/far"
  { $CLANG $PORT_FLAGS $FAR_FLAGS "$@" -c "$src" -o "$P/far/$obj.tmp" && $(dirname "$CLANG")/llvm-objcopy $FAR_NAMES "$P/far/$obj.tmp" "$P/far/$obj.o"; rm -f "$P/far/$obj.tmp"; } &
}

port_finish() {
  port_cc "$VP/port/rt/rt.cpp" p_rt -fno-builtin
  for f in vfs vfs_disk folders gamestore libc libc_files; do port_cc "$VP/port/rt/$f.cpp" "p_$f" -fno-builtin; done
  port_cc "$VP/port/rt/bigmem.cpp" p_bigmem -fno-builtin -I"$GAME"
  for f in cxx cxx_threads; do port_cc "$VP/port/rt/$f.cpp" "p_$f"; done
  wait
  $CLANG --target=x86_64-unknown-freebsd -c "$GAME/game_imports.S" -o "$P/p_imports.o"
  printf '    .section .lrodata.bundle,"al",@progbits\n    .globl vp_bundle\n    .hidden vp_bundle\n    .balign 16\nvp_bundle:\n    .incbin "%s"\n    .globl vp_bundle_end\n    .hidden vp_bundle_end\nvp_bundle_end:\n    .section .data.bundle,"aw",@progbits\n    .globl vp_bundle_at\n    .hidden vp_bundle_at\n    .balign 8\nvp_bundle_at:\n    .quad vp_bundle, vp_bundle_end\n' "$OUT/bundle.bin" > "$OUT/bundle.S"
  $CLANG --target=x86_64-unknown-freebsd -c "$OUT/bundle.S" -o "$P/p_bundle.o"
  $CLANG $FLAGS -c "$VP/port/rt/host_api.cpp" -o "$P/p_host_api.o"
  for o in $PORT_WANT; do [ -f "$P/$o.o" ] || { echo "no compilo: $o"; exit 1; }; done
}
