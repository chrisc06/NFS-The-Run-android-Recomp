#pragma once

#include <cstdint>
#include <string_view>

#include <rex/platform.h>

namespace rex {

// Zero until the first numbered level. Shared front-end bundles can also open during a race.
[[nodiscard]] REX_API std::uint32_t GetActiveLevelId() noexcept;

#if REX_PLATFORM_ANDROID
// Publish only an identifier. Pipeline work belongs on the graphics thread.
REX_API void NotifyLevelFileOpened(std::string_view path) noexcept;
#endif

}  // namespace rex
