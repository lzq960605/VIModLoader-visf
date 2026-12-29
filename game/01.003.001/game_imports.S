    .text
    .globl game_malloc
    .hidden game_malloc
    .type game_malloc, @function
game_malloc:
    movabsq $0xa746ac0, %r11
    jmpq *(%r11)
    .globl game_free
    .hidden game_free
    .type game_free, @function
game_free:
    movabsq $0xa746500, %r11
    jmpq *(%r11)
    .globl memcpy
    .hidden memcpy
    .type memcpy, @function
memcpy:
    movabsq $0xa746ad0, %r11
    jmpq *(%r11)
    .globl memmove
    .hidden memmove
    .type memmove, @function
memmove:
    movabsq $0xa747398, %r11
    jmpq *(%r11)
    .globl memset
    .hidden memset
    .type memset, @function
memset:
    movabsq $0xa746ac8, %r11
    jmpq *(%r11)
    .globl memcmp
    .hidden memcmp
    .type memcmp, @function
memcmp:
    movabsq $0xa746908, %r11
    jmpq *(%r11)
    .globl memchr
    .hidden memchr
    .type memchr, @function
memchr:
    movabsq $0xa746160, %r11
    jmpq *(%r11)
    .globl strlen
    .hidden strlen
    .type strlen, @function
strlen:
    movabsq $0xa746168, %r11
    jmpq *(%r11)
    .globl strcmp
    .hidden strcmp
    .type strcmp, @function
strcmp:
    movabsq $0xa746158, %r11
    jmpq *(%r11)
    .globl strncmp
    .hidden strncmp
    .type strncmp, @function
strncmp:
    movabsq $0xa7461b0, %r11
    jmpq *(%r11)
    .globl strncpy
    .hidden strncpy
    .type strncpy, @function
strncpy:
    movabsq $0xa7462a0, %r11
    jmpq *(%r11)
    .globl strcpy
    .hidden strcpy
    .type strcpy, @function
strcpy:
    movabsq $0xa746260, %r11
    jmpq *(%r11)
    .globl strcat
    .hidden strcat
    .type strcat, @function
strcat:
    movabsq $0xa7463d8, %r11
    jmpq *(%r11)
    .globl strchr
    .hidden strchr
    .type strchr, @function
strchr:
    movabsq $0xa746180, %r11
    jmpq *(%r11)
    .globl strrchr
    .hidden strrchr
    .type strrchr, @function
strrchr:
    movabsq $0xa7461f8, %r11
    jmpq *(%r11)
    .globl strstr
    .hidden strstr
    .type strstr, @function
strstr:
    movabsq $0xa7462a8, %r11
    jmpq *(%r11)
    .globl strcasecmp
    .hidden strcasecmp
    .type strcasecmp, @function
strcasecmp:
    movabsq $0xa746208, %r11
    jmpq *(%r11)
    .globl strtol
    .hidden strtol
    .type strtol, @function
strtol:
    movabsq $0xa746298, %r11
    jmpq *(%r11)
    .globl strtoll
    .hidden strtoll
    .type strtoll, @function
strtoll:
    movabsq $0xa7468f0, %r11
    jmpq *(%r11)
    .globl strtoull
    .hidden strtoull
    .type strtoull, @function
strtoull:
    movabsq $0xa7462d0, %r11
    jmpq *(%r11)
    .globl strtod
    .hidden strtod
    .type strtod, @function
strtod:
    movabsq $0xa7466f0, %r11
    jmpq *(%r11)
    .globl strtof
    .hidden strtof
    .type strtof, @function
strtof:
    movabsq $0xa7466e8, %r11
    jmpq *(%r11)
    .globl snprintf
    .hidden snprintf
    .type snprintf, @function
snprintf:
    movabsq $0xa746448, %r11
    jmpq *(%r11)
    .globl vsnprintf
    .hidden vsnprintf
    .type vsnprintf, @function
vsnprintf:
    movabsq $0xa7461d0, %r11
    jmpq *(%r11)
    .globl sscanf
    .hidden sscanf
    .type sscanf, @function
sscanf:
    movabsq $0xa746268, %r11
    jmpq *(%r11)
    .globl sin
    .hidden sin
    .type sin, @function
sin:
    movabsq $0xa747358, %r11
    jmpq *(%r11)
    .globl cos
    .hidden cos
    .type cos, @function
cos:
    movabsq $0xa7472d0, %r11
    jmpq *(%r11)
    .globl tan
    .hidden tan
    .type tan, @function
tan:
    movabsq $0xa747380, %r11
    jmpq *(%r11)
    .globl asin
    .hidden asin
    .type asin, @function
asin:
    movabsq $0xa747298, %r11
    jmpq *(%r11)
    .globl acos
    .hidden acos
    .type acos, @function
acos:
    movabsq $0xa747288, %r11
    jmpq *(%r11)
    .globl atan
    .hidden atan
    .type atan, @function
atan:
    movabsq $0xa7472a8, %r11
    jmpq *(%r11)
    .globl atan2
    .hidden atan2
    .type atan2, @function
atan2:
    movabsq $0xa7472b8, %r11
    jmpq *(%r11)
    .globl sinf
    .hidden sinf
    .type sinf, @function
sinf:
    movabsq $0xa747360, %r11
    jmpq *(%r11)
    .globl cosf
    .hidden cosf
    .type cosf, @function
cosf:
    movabsq $0xa7472d8, %r11
    jmpq *(%r11)
    .globl tanf
    .hidden tanf
    .type tanf, @function
tanf:
    movabsq $0xa747388, %r11
    jmpq *(%r11)
    .globl asinf
    .hidden asinf
    .type asinf, @function
asinf:
    movabsq $0xa7472a0, %r11
    jmpq *(%r11)
    .globl acosf
    .hidden acosf
    .type acosf, @function
acosf:
    movabsq $0xa747290, %r11
    jmpq *(%r11)
    .globl atanf
    .hidden atanf
    .type atanf, @function
atanf:
    movabsq $0xa7472b0, %r11
    jmpq *(%r11)
    .globl atan2f
    .hidden atan2f
    .type atan2f, @function
atan2f:
    movabsq $0xa7472c0, %r11
    jmpq *(%r11)
    .globl pow
    .hidden pow
    .type pow, @function
pow:
    movabsq $0xa747348, %r11
    jmpq *(%r11)
    .globl powf
    .hidden powf
    .type powf, @function
powf:
    movabsq $0xa747350, %r11
    jmpq *(%r11)
    .globl exp
    .hidden exp
    .type exp, @function
exp:
    movabsq $0xa7472e0, %r11
    jmpq *(%r11)
    .globl expf
    .hidden expf
    .type expf, @function
expf:
    movabsq $0xa7472e8, %r11
    jmpq *(%r11)
    .globl log
    .hidden log
    .type log, @function
log:
    movabsq $0xa747318, %r11
    jmpq *(%r11)
    .globl logf
    .hidden logf
    .type logf, @function
logf:
    movabsq $0xa747320, %r11
    jmpq *(%r11)
    .globl log2
    .hidden log2
    .type log2, @function
log2:
    movabsq $0xa747330, %r11
    jmpq *(%r11)
    .globl fmod
    .hidden fmod
    .type fmod, @function
fmod:
    movabsq $0xa747300, %r11
    jmpq *(%r11)
    .globl fmodf
    .hidden fmodf
    .type fmodf, @function
fmodf:
    movabsq $0xa747308, %r11
    jmpq *(%r11)
    .globl qsort
    .hidden qsort
    .type qsort, @function
qsort:
    movabsq $0xa746190, %r11
    jmpq *(%r11)
    .globl sceKernelVirtualQuery
    .hidden sceKernelVirtualQuery
    .type sceKernelVirtualQuery, @function
sceKernelVirtualQuery:
    movabsq $0xa746ab8, %r11
    jmpq *(%r11)
    .globl gettimeofday
    .hidden gettimeofday
    .type gettimeofday, @function
gettimeofday:
    movabsq $0xa747258, %r11
    jmpq *(%r11)
    .globl strncasecmp
    .hidden strncasecmp
    .type strncasecmp, @function
strncasecmp:
    movabsq $0xa746200, %r11
    jmpq *(%r11)
    .globl bcmp
    .hidden bcmp
    .type bcmp, @function
bcmp:
    movabsq $0xa746178, %r11
    jmpq *(%r11)
    .globl __error
    .hidden __error
    .type __error, @function
__error:
    movabsq $0xa7466e0, %r11
    jmpq *(%r11)
    .globl sceImeDialogInit
    .hidden sceImeDialogInit
    .type sceImeDialogInit, @function
sceImeDialogInit:
    movabsq $0xa7468e0, %r11
    jmpq *(%r11)
    .globl sceImeDialogGetStatus
    .hidden sceImeDialogGetStatus
    .type sceImeDialogGetStatus, @function
sceImeDialogGetStatus:
    movabsq $0xa7468c0, %r11
    jmpq *(%r11)
    .globl sceImeDialogGetResult
    .hidden sceImeDialogGetResult
    .type sceImeDialogGetResult, @function
sceImeDialogGetResult:
    movabsq $0xa7468c8, %r11
    jmpq *(%r11)
    .globl sceImeDialogTerm
    .hidden sceImeDialogTerm
    .type sceImeDialogTerm, @function
sceImeDialogTerm:
    movabsq $0xa7468d0, %r11
    jmpq *(%r11)
    .globl sceUserServiceGetInitialUser
    .hidden sceUserServiceGetInitialUser
    .type sceUserServiceGetInitialUser, @function
sceUserServiceGetInitialUser:
    movabsq $0xa7463c8, %r11
    jmpq *(%r11)
    .section .note.GNU-stack,"",@progbits
