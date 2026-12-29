#ifndef SCREEN_PAGE
#define SCREEN_PAGE "screen/page.html"
#endif
#ifdef __APPLE__
#define NAME(x) _##x
    .const
#else
#define NAME(x) x
    .section .rodata
#endif
    .globl NAME(screen_page_begin), NAME(screen_page_end)
NAME(screen_page_begin):
    .incbin SCREEN_PAGE
NAME(screen_page_end):
    .byte 0
    .globl NAME(screen_font_begin), NAME(screen_font_end)
NAME(screen_font_begin):
#ifdef SCREEN_FONT
    .incbin SCREEN_FONT
#endif
NAME(screen_font_end):
    .byte 0
#ifndef __APPLE__
    .section .note.GNU-stack,"",@progbits
#endif
