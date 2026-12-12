#include <rex/level_signal.h>

#include <atomic>
#include <cstdlib>

namespace rex {
namespace {

std::atomic<std::uint32_t> active_level{0};

#if REX_PLATFORM_ANDROID
bool EqualAscii(std::string_view a, std::string_view b) noexcept {
  if (a.size() != b.size()) return false;
  auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
  for (size_t i = 0; i < a.size(); ++i) {
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return true;
}

std::string_view PopComponent(std::string_view& path) noexcept {
  const auto separator = path.find_last_of("/\\");
  if (separator == std::string_view::npos) {
    const auto component = path;
    path = {};
    return component;
  }
  const auto component = path.substr(separator + 1);
  path = path.substr(0, separator);
  return component;
}

std::uint32_t LevelFromBundle(std::string_view path) noexcept {
  const auto file = PopComponent(path);
  const auto dot = file.rfind('.');
  if (dot == std::string_view::npos ||
      !(EqualAscii(file.substr(dot), ".toc") || EqualAscii(file.substr(dot), ".sb"))) {
    return 0;
  }
  // Only the main bundle matches its parent. Ignore delayed *_Terrain streams and shared UI.
  const auto level = PopComponent(path);
  if (level.size() < 12 || !EqualAscii(level.substr(0, 6), "level_") || level[10] != '_' ||
      !EqualAscii(file.substr(0, dot), level) || !EqualAscii(PopComponent(path), "levels") ||
      !EqualAscii(PopComponent(path), "_c4")) {
    return 0;
  }
  std::uint32_t id = 0;
  for (const char digit : level.substr(6, 4)) {
    if (digit < '0' || digit > '9') return 0;
    id = id * 10 + static_cast<std::uint32_t>(digit - '0');
  }
  return id;
}
#endif

}  // namespace

std::uint32_t GetActiveLevelId() noexcept {
  return active_level.load(std::memory_order_relaxed);
}

#if REX_PLATFORM_ANDROID
void NotifyLevelFileOpened(std::string_view path) noexcept {
  static const bool enabled = [] {
    const char* setting = std::getenv("NFS_LEVEL_PRELOAD");
    return setting && std::string_view(setting) == "1";
  }();
  if (!enabled) return;
  if (const auto id = LevelFromBundle(path)) {
    active_level.store(id, std::memory_order_relaxed);
  }
}
#endif

}  // namespace rex
