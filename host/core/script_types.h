// Based on ViceHook (MIT). See THIRD-PARTY.md.
#pragma once
#include <stdint.h>

namespace vp {

constexpr uint64_t kObjectTask = 0x5A67CA801EB43EC7ull;
constexpr uint64_t kVehicleTask = 0xB160382E3F59FF92ull;
constexpr uint64_t kPedTask = 0x50C400F33D4A0D55ull;
constexpr uint64_t kCreateObject = 0xB5D931480F975EE7ull;
constexpr uint64_t kCreateVehicle = 0xE964952958DEF7B3ull;
constexpr uint64_t kCreatePed = 0x84FAC91ED5FE7B56ull;
constexpr uint64_t kSetEntityVisible = 0x37B27ED0E86B4B03ull;
constexpr uint64_t kEntityExists = 0xD1F0E9882BD42914ull;
constexpr uint64_t kGetEntityCoords = 0x6C660BB25792A0F9ull;
constexpr uint64_t kPlaceEntity = 0x53E25C7ADC65CCAEull;
constexpr uint64_t kSetEntityHeading = 0xBA3B9AE430D463F9ull;
constexpr uint64_t kFreezeEntity = 0x294E68AB82610485ull;
constexpr uint64_t kMissionEntity = 0xF7D1A79123E63D77ull;
constexpr uint64_t kDeleteEntity = 0x42E65B68B32C7387ull;

}
