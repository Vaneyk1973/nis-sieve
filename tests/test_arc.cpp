#include "arc.hpp"

#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <string>
#include <vector>

using Where = ArcCache::Where;

int failures = 0;

auto expect(bool condition, std::string_view name) -> void {
  std::cout << (condition ? "ok   " : "FAIL ") << name << '\n';
  failures += !condition;
}

auto same(const ArcCache &cache, Where where, std::initializer_list<std::string> want) -> bool {
  const auto &got = cache.items(where);
  return std::vector(got.begin(), got.end()) == std::vector(want);
}

auto request_all(ArcCache &cache, std::initializer_list<std::string> trace) -> std::vector<bool> {
  std::vector<bool> hits;
  for (const auto &id : trace)
    hits.push_back(cache.request(id));
  return hits;
}

auto test_known_example() -> void {
  ArcCache cache(4);
  const auto hits = request_all(cache, {"A", "B", "C", "D", "A", "B", "E", "F", "G", "A", "B"});
  expect(hits == std::vector<bool>{false, false, false, false, true, true, false, false, false,
                                   true, true},
         "hit and miss sequence on the 11-request example");
  expect(cache.get_hits() == 4 && cache.get_misses() == 7 && cache.get_evictions() == 3,
         "4 hits, 7 misses, 3 evictions");
  expect(same(cache, Where::T1, {"F", "G"}) && same(cache, Where::T2, {"A", "B"}) &&
             same(cache, Where::B1, {"D", "E"}) && same(cache, Where::B2, {}),
         "lists before the ghost hit");
  expect(cache.target() == 0.0 && cache.get_metadata_writes() == 0,
         "target of T1 is not written before the ghost hit");

  expect(!cache.request("E"), "request to a ghost is a miss");
  expect(cache.target() == 1.0 && cache.get_metadata_writes() == 1,
         "ghost hit in B1 raises the target to 1");
  expect(same(cache, Where::T1, {"G"}) && same(cache, Where::T2, {"A", "B", "E"}) &&
             same(cache, Where::B1, {"D", "F"}),
         "F is evicted to B1 and E goes straight to T2");
}

auto test_loop_fits_in_cache() -> void {
  ArcCache cache(3);
  for (int round = 0; round < 5; ++round)
    request_all(cache, {"1", "2", "3"});
  expect(cache.get_misses() == 3 && cache.get_evictions() == 0,
         "a loop that fits misses only on first access");
}

auto test_capacity_one() -> void {
  ArcCache cache(1);
  expect(request_all(cache, {"1", "1", "2"}) == std::vector<bool>{false, true, false},
         "capacity 1 keeps only the last object");
  expect(cache.items(Where::T1).size() + cache.items(Where::T2).size() == 1,
         "capacity 1 holds one object");
}

auto test_both_ghost_lists() -> void {
  ArcCache cache(2);
  request_all(cache, {"1", "2", "1", "3"});
  expect(same(cache, Where::B1, {"2"}), "B1 remembers the evicted recent object");
  expect(!cache.request("2") && cache.target() == 1.0, "B1 hit raises the target");
  expect(same(cache, Where::B2, {"1"}), "replacement moves the frequent object to B2");
  expect(!cache.request("1") && cache.target() == 0.0, "B2 hit lowers the target");
  expect(same(cache, Where::T2, {"2", "1"}) && same(cache, Where::B1, {"3"}),
         "lists after both ghost hits");
  expect(cache.get_misses() == 5 && cache.get_hits() == 1 && cache.get_evictions() == 3,
         "ghost hits count as misses");
}

auto test_zero_capacity() -> void {
  bool rejected = false;
  try {
    ArcCache invalid(0);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  expect(rejected, "zero capacity is rejected");
}

auto main() -> int {
  test_known_example();
  test_loop_fits_in_cache();
  test_capacity_one();
  test_both_ghost_lists();
  test_zero_capacity();
  std::cout << (failures == 0 ? "all checks passed" : "checks failed") << '\n';
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
