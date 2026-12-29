// Based on ViceHook (MIT). See THIRD-PARTY.md.
#pragma once
#include <stdint.h>

namespace vp {

constexpr uint64_t kFieldChanged = 0x635B9DBEC306DF1Dull;
constexpr uint64_t kPeekMessage = 0x0D8086C86FDC8EFCull;
constexpr uint32_t kCellphone = 0xC44A10D7u;
constexpr uint32_t kItemFocused = 0x984750E7u;
constexpr uint32_t kItemSelected = 0xB841988Cu;
constexpr uint32_t kTempExitScreen = 0xDE4D21CBu;
constexpr uint32_t kSettingsApp = 0xA4FEB6F7u;

constexpr uint64_t kPhoneModels[] = {0x1DB51F17073DEB43ull, 0xD174D76F6D51DA9Eull, 0x184A0CFF04EA2CF6ull};

}
