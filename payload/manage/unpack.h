#pragma once
#include <stddef.h>
#include <stdint.h>

#include <functional>

namespace manage {

using Take = std::function<size_t(uint8_t* to, size_t n)>;
using Give = std::function<bool(const uint8_t* from, size_t n)>;

enum class Unpacked { Good, Bad, Left };
Unpacked unpack(const Take& take, const Give& give, uint64_t size);

uint32_t crc32(uint32_t before, const uint8_t* from, size_t n);

}
