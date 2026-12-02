#include CACHE_HEADER

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using Cache = CACHE_CLASS;

constexpr std::size_t record_size = 24;
constexpr std::size_t id_offset = 4;

auto parse_capacity(std::string_view text) -> std::size_t {
  std::size_t capacity = 0;
  const auto end = text.data() + text.size();
  const auto [last, error] = std::from_chars(text.data(), end, capacity);
  if (error != std::errc{} || last != end || capacity == 0)
    throw std::invalid_argument("cache capacity must be a positive integer");
  return capacity;
}

auto replay(const char *path, std::size_t capacity) -> void {
  std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(path, "rb"),
                                                         &std::fclose);
  if (!file)
    throw std::runtime_error("cannot open trace");

  Cache cache(capacity);
  std::vector<unsigned char> buffer(record_size * 65536);
  std::uint64_t evictions_before = 0;
  while (true) {
    const std::size_t read = std::fread(buffer.data(), 1, buffer.size(), file.get());
    if (read % record_size != 0)
      throw std::runtime_error("trace size is not a multiple of the record size");
    for (std::size_t offset = 0; offset < read; offset += record_size) {
      std::uint64_t id = 0;
      std::memcpy(&id, buffer.data() + offset + id_offset, sizeof(id));
      const bool hit = cache.request(std::to_string(id));
      const auto evictions = cache.get_evictions();
      if (evictions - evictions_before > 1 || (hit && evictions != evictions_before))
        throw std::runtime_error("unexpected eviction count");
      evictions_before = evictions;
    }
    if (read < buffer.size())
      break;
  }
  if (cache.get_requests() == 0)
    throw std::runtime_error("trace is empty");

  std::cout << capacity << ',' << cache.get_requests() << ',' << cache.get_hits() << ','
            << cache.get_misses() << ',' << cache.get_list_inserts() << ','
            << cache.get_list_removes() << ',' << cache.get_scanned() << ','
            << cache.get_metadata_writes() << ',' << cache.get_evictions() << '\n';
}

auto main(int argc, char **argv) -> int {
  try {
    if (argc < 3)
      throw std::invalid_argument("usage: replay-trace TRACE CAPACITY...");
    std::cout << "capacity,requests,hits,misses,list_inserts,list_removes,scanned,"
                 "metadata_writes,evictions\n";
    for (int i = 2; i < argc; ++i)
      replay(argv[1], parse_capacity(argv[i]));
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
