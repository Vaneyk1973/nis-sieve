#include CACHE_HEADER

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using Cache = CACHE_CLASS;

auto counters(const BaseWebCache &cache) {
  return std::array{cache.get_list_inserts(), cache.get_list_removes(),
                    cache.get_scanned(), cache.get_metadata_writes(),
                    cache.get_evictions()};
}

auto read_trace(const char *path) -> std::vector<std::string> {
  std::ifstream input(path);
  if (!input)
    throw std::runtime_error("cannot open trace");

  std::vector<std::string> trace;
  for (std::string id; input >> id;) {
    if (id.find_first_not_of("0123456789") != std::string::npos)
      throw std::runtime_error("expected a numeric object ID");
    trace.push_back(id);
    if (trace.size() > 64)
      throw std::runtime_error("KT2 replay accepts at most 64 requests");
  }
  if (input.bad() || trace.empty())
    throw std::runtime_error("trace is unreadable or empty");
  return trace;
}

auto replay(const std::vector<std::string> &trace, std::size_t capacity) -> void {
  Cache cache(capacity);
  std::vector<std::string_view> resident;
  std::cout << "request,object,hit,evicted,list_inserts,list_removes,scanned,"
               "metadata_writes,evictions\n";
  for (std::size_t i = 0; i < trace.size(); ++i) {
    const auto before = counters(cache);
    const auto &id = trace[i];
    // The binary replay also passes a temporary string as the request ID.
    const bool hit = cache.request(std::string(id));
    const auto after = counters(cache);
    const bool eviction = !hit && resident.size() == capacity;
    if (cache.get_requests() != i + 1 ||
        hit != (std::ranges::find(resident, id) != resident.end()) ||
        after.back() - before.back() != eviction)
      throw std::runtime_error("cache invariant failed at request " +
                               std::to_string(i + 1));

    std::string_view evicted;
    if (eviction) {
      auto victim = resident.end();
      // shortcut: probe disposable replays for the short KT2 trace; expose an eviction event for large traces.
      for (auto candidate = resident.begin(); candidate != resident.end(); ++candidate) {
        Cache probe(capacity);
        for (std::size_t j = 0; j <= i; ++j)
          probe.request(trace[j]);
        if (!probe.request(*candidate)) {
          if (victim != resident.end())
            throw std::runtime_error("multiple objects evicted on one request");
          victim = candidate;
        }
      }
      if (victim == resident.end())
        throw std::runtime_error("recorded eviction has no victim");
      evicted = *victim;
      resident.erase(victim);
    }
    if (!hit)
      resident.push_back(id);

    std::cout << i + 1 << ',' << id << ',' << hit << ',' << evicted;
    for (std::size_t n = 0; n < after.size(); ++n)
      std::cout << ',' << after[n] - before[n];
    std::cout << '\n';
  }
}

auto main(int argc, char **argv) -> int {
  try {
    if (argc != 3)
      throw std::invalid_argument("usage: replay-kt2 TRACE CAPACITY");
    std::size_t capacity = 0;
    const std::string_view argument(argv[2]);
    const auto end = argument.data() + argument.size();
    const auto [last, error] = std::from_chars(argument.data(), end, capacity);
    if (error != std::errc{} || last != end || capacity == 0)
      throw std::invalid_argument("cache capacity must be a positive integer");
    replay(read_trace(argv[1]), capacity);
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
