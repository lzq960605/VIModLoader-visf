#pragma once
#include <stdint.h>

#include "win.h"

namespace vp {
namespace pe {

struct CrtHead { uint64_t size; void* raw; };
void* crt_malloc(uint64_t n);
uint64_t crt_print(char* out, uint64_t cap, const char* format, const uint64_t* args, bool wide = false);
void crt_say(const char* text, uint64_t n);
int* crt_errno();

const Table* crt_text_table();
const Table* crt_file_table();
const Table* crt_time_table();

}
}
