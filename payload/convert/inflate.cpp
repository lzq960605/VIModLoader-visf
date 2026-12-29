#include "inflate.h"

#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "../../ref/stb/stb_image.h"
#pragma clang diagnostic pop

namespace convert {
bool inflate(const void* from, size_t n, void* to, size_t size) {
    return stbi_zlib_decode_buffer(static_cast<char*>(to), static_cast<int>(size), static_cast<const char*>(from), static_cast<int>(n)) == static_cast<int>(size);
}
bool inflate_raw(const void* from, size_t n, void* to, size_t size) {
    return stbi_zlib_decode_noheader_buffer(static_cast<char*>(to), static_cast<int>(size), static_cast<const char*>(from), static_cast<int>(n)) == static_cast<int>(size);
}
}
