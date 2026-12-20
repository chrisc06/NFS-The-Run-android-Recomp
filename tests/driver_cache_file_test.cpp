// Standalone. Uses the bundled Vulkan headers without linking a driver.
// c++ -std=c++20 -Irexglue-sdk-source/thirdparty/Vulkan-Headers/include tests/driver_cache_file_test.cpp

#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/driver_cache_file.h"

#include <chrono>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {
namespace fs = std::filesystem;
using rex::gpu::vulkan::DriverCacheFile;
using Header = VkPipelineCacheHeaderVersionOne;
using Bytes = std::vector<char>;
constexpr size_t too_large = (128u << 20) + 1;
static_assert(!std::is_copy_constructible_v<DriverCacheFile>);

#define CHECK(expr) \
  do { \
    if (!(expr)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #expr); \
  } while (false)

struct Scratch {
  fs::path dir = fs::current_path() /
                 ("driver-cache-test-" + std::to_string(
                     std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::path file = dir / "level.vkcache";
  fs::path temp = dir / "level.vkcache.tmp";
  Scratch() { CHECK(fs::create_directory(dir)); }
  ~Scratch() {
    std::error_code ec;
    fs::remove(temp / "sentinel", ec);
    fs::remove(temp, ec);
    fs::remove(file, ec);
    fs::remove(dir, ec);
  }
};

VkPhysicalDeviceProperties Properties() {
  VkPhysicalDeviceProperties p{};
  p.vendorID = 0x13B5;
  p.deviceID = 123;
  p.pipelineCacheUUID[VK_UUID_SIZE - 1] = 45;
  return p;
}

Header ValidHeader() {
  auto p = Properties();
  Header h{};
  h.headerSize = sizeof(h);
  h.headerVersion = VK_PIPELINE_CACHE_HEADER_VERSION_ONE;
  h.vendorID = p.vendorID;
  h.deviceID = p.deviceID;
  std::memcpy(h.pipelineCacheUUID, p.pipelineCacheUUID, VK_UUID_SIZE);
  return h;
}

Bytes Blob(size_t payload, Header h = ValidHeader()) {
  Bytes bytes(sizeof(h) + payload);
  std::memcpy(bytes.data(), &h, sizeof(h));
  for (size_t i = 0; i < payload; ++i) bytes[sizeof(h) + i] = char(i % 128);
  return bytes;
}

void Write(const fs::path& path, const Bytes& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), std::streamsize(bytes.size()));
  out.close();
  CHECK(out.good());
}

Bytes Read(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  CHECK(in.good());
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The opaque device handle carries the fake state. Record callback errors
// instead of throwing through Vulkan or the cache owner's destructor.
struct Driver {
  std::vector<Bytes> attempts;
  Bytes result;
  size_t size_override = 0;
  unsigned failures = 0, queries = 0, copies = 0, destroys = 0;
  VkResult query_result = VK_SUCCESS, read_result = VK_SUCCESS;
  bool short_read = false, ok = true;

  VkDevice device() { return reinterpret_cast<VkDevice>(this); }
  VkPipelineCache handle() { return reinterpret_cast<VkPipelineCache>(this); }

  static VKAPI_ATTR VkResult VKAPI_CALL Create(VkDevice device, const VkPipelineCacheCreateInfo* info,
                                               const VkAllocationCallbacks*, VkPipelineCache* cache) {
    auto& d = *reinterpret_cast<Driver*>(device);
    d.ok &= info->sType == VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO &&
            bool(info->pInitialData) == bool(info->initialDataSize);
    auto& bytes = d.attempts.emplace_back(info->initialDataSize);
    if (!bytes.empty() && info->pInitialData) {
      std::memcpy(bytes.data(), info->pInitialData, bytes.size());
    }
    *cache = d.handle();  // A failed call's output must never be used or destroyed.
    return d.attempts.size() <= d.failures ? VK_ERROR_INITIALIZATION_FAILED : VK_SUCCESS;
  }

  static VKAPI_ATTR VkResult VKAPI_CALL Get(VkDevice device, VkPipelineCache cache, size_t* size,
                                            void* data) {
    auto& d = *reinterpret_cast<Driver*>(device);
    d.ok &= cache == d.handle() && !d.destroys;
    if (!data) {
      ++d.queries;
      *size = d.size_override ? d.size_override : d.result.size();
      return d.query_result;
    }
    ++d.copies;
    if (*size != d.result.size()) {
      d.ok = false;
      return VK_INCOMPLETE;
    }
    std::memcpy(data, d.result.data(), *size);
    if (d.short_read) --*size;
    return d.read_result;
  }

  static VKAPI_ATTR void VKAPI_CALL Destroy(VkDevice device, VkPipelineCache cache,
                                            const VkAllocationCallbacks*) {
    auto& d = *reinterpret_cast<Driver*>(device);
    d.ok &= cache == d.handle();
    ++d.destroys;
  }

  void Run(const fs::path& file, size_t expected_loaded, bool success = true) {
    {
      DriverCacheFile owner(file, device(), Properties(), Create, Get, Destroy);
      CHECK(owner.get() == (success ? handle() : VK_NULL_HANDLE));
      CHECK(owner.loaded_bytes() == expected_loaded);
      CHECK(!queries && !destroys);
    }
    CHECK(ok && queries == unsigned(success) && destroys == unsigned(success));
  }
};

void RoundTrip() {
  Scratch tmp;
  Driver cold;
  cold.result = Blob(256);
  cold.Run(tmp.file, 0);
  CHECK(cold.attempts == std::vector<Bytes>{Bytes{}});
  CHECK(cold.copies == 1 && Read(tmp.file) == cold.result && !fs::exists(tmp.temp));
  for (size_t payload : {256u, 32u}) {
    Driver warm;
    warm.result = Blob(payload);
    warm.result.back() ^= 1;
    warm.Run(tmp.file, cold.result.size());
    CHECK(warm.attempts == std::vector<Bytes>{cold.result});
    CHECK(!warm.copies && Read(tmp.file) == cold.result);
  }
  Driver grown;
  grown.result = Blob(500);
  grown.Run(tmp.file, cold.result.size());
  CHECK(grown.copies == 1 && Read(tmp.file) == grown.result && !fs::exists(tmp.temp));
}

void PartialBatch() {
  Scratch tmp;
  using Clock = DriverCacheFile::Clock;
  const auto early = Clock::now();
  const auto late = early + std::chrono::minutes(1);
  Driver driver;
  driver.result = Blob(256);
  {
    DriverCacheFile owner(tmp.file, driver.device(), Properties(), Driver::Create,
                          Driver::Get, Driver::Destroy);
    owner.Checkpoint(early);
    CHECK(!driver.queries);
    owner.Checkpoint(late);
    CHECK(driver.copies == 1 && Read(tmp.file) == driver.result);
    driver.result = Blob(512);
    owner.Checkpoint(late + std::chrono::minutes(1));
    CHECK(driver.queries == 1 && Read(tmp.file) == Blob(256));
  }
  CHECK(driver.copies == 2 && Read(tmp.file) == driver.result);
  Driver retry;
  retry.result = Blob(768);
  {
    DriverCacheFile owner(tmp.file, retry.device(), Properties(), Driver::Create,
                          Driver::Get, Driver::Destroy);
    retry.read_result = VK_INCOMPLETE;
    owner.Checkpoint(late);
    CHECK(Read(tmp.file) == driver.result);
    retry.read_result = VK_SUCCESS;
  }
  CHECK(retry.copies == 2 && Read(tmp.file) == retry.result);
  Driver unchanged;
  unchanged.result = Blob(1024);
  {
    DriverCacheFile owner(tmp.file, unchanged.device(), Properties(), Driver::Create,
                          Driver::Get, Driver::Destroy);
    owner.Checkpoint(late);
  }
  CHECK(unchanged.copies == 1 && Read(tmp.file) == unchanged.result);
}

void RejectBadFiles() {
  Scratch tmp;
  auto reject = [&] {
    Driver d;
    d.Run(tmp.file, 0);
    CHECK(d.attempts == std::vector<Bytes>{Bytes{}});
  };
  auto bad = [&](auto change) {
    auto h = ValidHeader();
    change(h);
    Write(tmp.file, Blob(17, h));
    reject();
  };
  bad([](Header& h) { --h.headerSize; });
  bad([](Header& h) { h.headerVersion = VK_PIPELINE_CACHE_HEADER_VERSION_MAX_ENUM; });
  bad([](Header& h) { ++h.vendorID; });
  bad([](Header& h) { ++h.deviceID; });
  bad([](Header& h) { ++h.pipelineCacheUUID[VK_UUID_SIZE - 1]; });
  Write(tmp.file, Blob(0));
  reject();
  fs::resize_file(tmp.file, sizeof(Header) - 1);
  reject();
  Write(tmp.file, Blob(1));
  fs::resize_file(tmp.file, too_large);
  reject();
  CHECK(fs::file_size(tmp.file) == too_large);
}

void CreateFailures() {
  Scratch tmp;
  Driver missing;
  for (int i = 0; i < 3; ++i) {
    DriverCacheFile disabled(tmp.file, missing.device(), Properties(),
                             i == 0 ? nullptr : Driver::Create, i == 1 ? nullptr : Driver::Get,
                             i == 2 ? nullptr : Driver::Destroy);
    CHECK(!disabled.get() && !disabled.loaded_bytes());
  }
  CHECK(missing.attempts.empty() && !missing.queries && !missing.destroys);

  Driver empty;
  empty.failures = 1;
  empty.Run(tmp.file, 0, false);
  CHECK(empty.attempts.size() == 1);

  const auto original = Blob(128);
  Write(tmp.file, original);
  for (unsigned failures : {2u, 1u}) {
    Driver d;
    d.failures = failures;
    d.result = Blob(16);
    d.Run(tmp.file, 0, failures == 1);
    CHECK((d.attempts == std::vector<Bytes>{original, Bytes{}}));
    CHECK(Read(tmp.file) == (failures == 1 ? d.result : original));
  }
}

void PreserveLastGoodFile() {
  Scratch tmp;
  const auto original = Blob(50);
  Write(tmp.file, original);
  auto attempt = [&](auto setup, unsigned reads) {
    Driver d;
    d.result = Blob(100);
    setup(d);
    d.Run(tmp.file, original.size());
    CHECK(d.copies == reads && Read(tmp.file) == original && !fs::exists(tmp.temp));
  };
  attempt([](Driver& d) { d.query_result = VK_ERROR_DEVICE_LOST; }, 0);
  attempt([](Driver& d) { d.size_override = too_large; }, 0);
  attempt([](Driver& d) { d.read_result = VK_INCOMPLETE; }, 1);
  attempt([](Driver& d) { d.read_result = VK_ERROR_OUT_OF_HOST_MEMORY; }, 1);
  attempt([](Driver& d) { d.short_read = true; }, 1);

  // Deterministic failure even with write permissions on the test directory.
  CHECK(fs::create_directory(tmp.temp));
  Write(tmp.temp / "sentinel", original);
  Driver blocked;
  blocked.result = Blob(100);
  blocked.Run(tmp.file, original.size());
  CHECK(blocked.copies == 1 && Read(tmp.file) == original);
  CHECK(Read(tmp.temp / "sentinel") == original);
}

}  // namespace

int main() {
  try {
    RoundTrip();
    PartialBatch();
    RejectBadFiles();
    CreateFailures();
    PreserveLastGoodFile();
    std::cout << "Driver cache file tests passed.\n";
  } catch (const std::exception& e) {
    std::cerr << "Driver cache file test failed at " << e.what() << '\n';
    return 1;
  }
}
