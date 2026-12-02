#pragma once

#include "cache.hpp"

#include <cstddef>
#include <list>
#include <stdexcept>
#include <string>
#include <unordered_map>

class LruCache : public BaseWebCache {
public:
  explicit LruCache(std::size_t capacity) : capacity_(capacity) {
    if (capacity_ == 0)
      throw std::invalid_argument("cache capacity must be positive");
  }

  LruCache(const LruCache &) = delete;
  auto operator=(const LruCache &) -> LruCache & = delete;

protected:
  auto handle_request(std::string_view id) & -> bool override {
    if (const auto found = index_.find(id); found != index_.end()) {
      if (found->second != entries_.begin()) {
        entries_.splice(entries_.begin(), entries_, found->second);
        record_list_remove();
        record_list_insert();
      }
      return true;
    }

    entries_.emplace_front(id);
    try {
      index_.emplace(entries_.front(), entries_.begin());
    } catch (...) {
      entries_.pop_front();
      throw;
    }
    record_list_insert();

    if (index_.size() > capacity_) {
      index_.erase(entries_.back());
      entries_.pop_back();
      record_list_remove();
      record_eviction();
    }
    return false;
  }

private:
  std::size_t capacity_;
  std::list<std::string> entries_;
  std::unordered_map<std::string_view, std::list<std::string>::iterator> index_;
};
