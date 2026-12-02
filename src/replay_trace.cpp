#include "replay_trace.hpp"

#include "cache.hpp"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr std::size_t record_size = 24;
constexpr std::size_t id_offset = 4;
} // namespace

auto replay_binary(const char *path, std::size_t capacity, BaseWebCache &cache)
    -> void {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    throw std::runtime_error("cannot open trace");

  std::vector<char> buffer(record_size * 65536);
  std::uint64_t evictions_before = 0;
  while (true) {
    file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto read = static_cast<std::size_t>(file.gcount());
    if (read % record_size != 0)
      throw std::runtime_error(
          "trace size is not a multiple of the record size");
    for (std::size_t offset = 0; offset < read; offset += record_size) {
      std::uint64_t id = 0;
      std::memcpy(&id, buffer.data() + offset + id_offset, sizeof(id));
      const bool hit = cache.request(std::to_string(id));
      const auto evictions = cache.get_evictions();
      if (evictions - evictions_before > 1 ||
          (hit && evictions != evictions_before))
        throw std::runtime_error("unexpected eviction count");
      evictions_before = evictions;
    }
    if (read < buffer.size())
      break;
  }
  if (cache.get_requests() == 0)
    throw std::runtime_error("trace is empty");

  std::cout << capacity << ',' << cache.get_requests() << ','
            << cache.get_hits() << ',' << cache.get_misses() << ','
            << cache.get_list_inserts() << ',' << cache.get_list_removes()
            << ',' << cache.get_scanned() << ',' << cache.get_metadata_writes()
            << ',' << cache.get_evictions() << '\n';
}
