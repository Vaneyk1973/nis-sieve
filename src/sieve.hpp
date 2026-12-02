#pragma once

#include "cache.hpp"

#include <list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

class SieveCache : public BaseWebCache {
public:
  explicit SieveCache(size_t cache_size) : cache_size(cache_size) {
    if (cache_size == 0) {
      throw std::runtime_error("Cache size must be non-zero");
    }
  }
  SieveCache(const SieveCache &) = delete;
  SieveCache &operator=(const SieveCache &) = delete;

protected:
  auto handle_request(std::string_view id) & -> bool override {
    if (const auto found = by_id.find(id); found != by_id.end()) {
      record_metadata_write();
      found->second->visited = true;

      return true;
    }

    if (entries.size() == cache_size) {
      auto it = hand.has_value() ? hand.value() : std::prev(entries.end());

      while (it->visited) {
        record_scanned();
        it->visited = false;
        record_metadata_write();
        if (it == entries.begin()) {
          it = std::prev(entries.end());
        } else {
          it--;
        }
      }
      record_scanned();
      hand =
          it == entries.begin() ? std::nullopt : std::optional(std::prev(it));

      record_eviction();
      by_id.erase(it->id);

      record_list_remove();
      entries.erase(it);
    }

    auto &entry = entries.emplace_front(CacheEntry{.visited = false, .id = std::string(id)});
    try {
      by_id.emplace(entry.id, &entry);
    } catch (...) {
      entries.pop_front();
      throw;
    }
    record_list_insert();
    record_metadata_write();

    return false;
  }

private:
  struct CacheEntry {
    bool visited;
    std::string id;
  };

  size_t cache_size;

  std::list<CacheEntry> entries;
  std::unordered_map<std::string_view, CacheEntry *> by_id;
  std::optional<std::list<CacheEntry>::iterator> hand;
};
