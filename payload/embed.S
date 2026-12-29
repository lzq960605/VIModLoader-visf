    .section .rodata
    .globl vp_host_begin, vp_host_end
    .balign 16
vp_host_begin:
    .incbin VP_HOST_BIN
vp_host_end:
#ifdef VP_TILE
    .globl vp_tile_begin, vp_tile_end
vp_tile_begin:
    .incbin VP_TILE
vp_tile_end:
#endif
    .section .note.GNU-stack,"",@progbits
