#include "arc.hpp"
#include "lru.hpp"
#include "replay_trace.hpp"
#include "sieve.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr auto usage = "usage: nis-sieve text POLICY TRACE CAPACITY\n"
                       "       nis-sieve binary POLICY TRACE CAPACITY...\n"
                       "POLICY: sieve, lru, arc";

auto parse_capacity(std::string_view text) -> std::size_t {
  std::size_t capacity = 0;
  const auto end = text.data() + text.size();
  const auto [last, error] = std::from_chars(text.data(), end, capacity);
  if (error != std::errc{} || last != end || capacity == 0)
    throw std::invalid_argument("cache capacity must be a positive integer");
  return capacity;
}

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

template <class Cache>
auto replay_text(const std::vector<std::string> &trace, std::size_t capacity)
    -> void {
  Cache cache(capacity);
  std::vector<std::string_view> resident;
  std::cout << "request,object,hit,evicted,list_inserts,list_removes,scanned,"
               "metadata_writes,evictions\n";
  for (std::size_t i = 0; i < trace.size(); ++i) {
    const auto before = counters(cache);
    const auto &id = trace[i];
    // Like binary replay, exercise requests whose ID is a temporary string.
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
      // Probe separate replays so that finding the victim doesn't alter the
      // counters.
      for (auto candidate = resident.begin(); candidate != resident.end();
           ++candidate) {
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

template <class Cache> auto run(int argc, char **argv) -> void {
  const std::string_view mode(argv[1]);
  if (mode == "text" && argc == 5) {
    const auto capacity = parse_capacity(argv[4]);
    replay_text<Cache>(read_trace(argv[3]), capacity);
  } else if (mode == "binary") {
    std::cout << binary_csv_header << '\n';
    for (int i = 4; i < argc; ++i) {
      const auto capacity = parse_capacity(argv[i]);
      Cache cache(capacity);
      replay_binary(argv[3], capacity, cache);
    }
  } else {
    throw std::invalid_argument(usage);
  }
}

} // namespace

auto main(int argc, char **argv) -> int {
  try {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
      std::cout << usage << '\n';
      return 0;
    }
    if (argc < 5)
      throw std::invalid_argument(usage);

    const std::string_view policy(argv[2]);
    if (policy == "sieve")
      run<SieveCache>(argc, argv);
    else if (policy == "lru")
      run<LruCache>(argc, argv);
    else if (policy == "arc")
      run<ArcCache>(argc, argv);
    else
      throw std::invalid_argument("unknown cache policy: " +
                                  std::string(policy));
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
