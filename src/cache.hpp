#pragma once

#include <cstdint>
#include <string_view>

class BaseWebCache {
public:
  auto request(std::string_view id) & -> bool {
    bool is_hit = handle_request(id);

    if (is_hit)
      hits++;
    else
      misses++;

    return is_hit;
  }

  auto get_misses() const & -> uint64_t { return misses; }
  auto get_hits() const & -> uint64_t { return hits; }
  auto get_requests() const & -> uint64_t { return misses + hits; }

  auto get_scanned() const & -> uint64_t { return scanned; }
  auto get_metadata_writes() const & -> uint64_t { return metadata_writes; }
  auto get_list_inserts() const & -> uint64_t { return list_inserts; }
  auto get_list_removes() const & -> uint64_t { return list_removes; }
  auto get_evictions() const & -> uint64_t { return evictions; }

protected:
  virtual auto handle_request(std::string_view id) & -> bool = 0;

  auto record_scanned() & -> void { scanned++; }
  auto record_metadata_write() & -> void { metadata_writes++; }
  auto record_list_insert() & -> void { list_inserts++; }
  auto record_list_remove() & -> void { list_removes++; }
  auto record_eviction() & -> void { evictions++; }

private:
  uint64_t misses = 0;
  uint64_t hits = 0;

  uint64_t scanned = 0;
  uint64_t metadata_writes = 0;

  uint64_t list_inserts = 0;
  uint64_t list_removes = 0;

  uint64_t evictions = 0;
};
