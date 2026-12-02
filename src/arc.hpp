#pragma once

#include "cache.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <list>
#include <stdexcept>
#include <string>
#include <unordered_map>

class ArcCache : public BaseWebCache {
public:
  enum class Where { T1, T2, B1, B2 };
  using List = std::list<std::string>;

  explicit ArcCache(std::size_t capacity) : capacity_(capacity) {
    if (capacity_ == 0)
      throw std::invalid_argument("cache capacity must be positive");
  }

  ArcCache(const ArcCache &) = delete;
  auto operator=(const ArcCache &) -> ArcCache & = delete;

  auto items(Where where) const & -> const List & {
    return lists_[static_cast<std::size_t>(where)];
  }
  auto target() const & -> double { return target_; }

protected:
  auto handle_request(std::string_view id) & -> bool override {
    const auto found = index_.find(id);
    bool hit = false;
    if (found == index_.end()) {
      on_new(id);
    } else if (auto &entry = found->second;
               entry.where == Where::B1 || entry.where == Where::B2) {
      on_ghost(entry);
    } else {
      hit = true;
      if (entry.where == Where::T1 || entry.pos != std::prev(list(Where::T2).end()))
        move_to(entry, Where::T2);
    }
    check_invariants();
    return hit;
  }

private:
  struct Entry {
    Where where;
    List::iterator pos;
  };

  auto list(Where where) & -> List & {
    return lists_[static_cast<std::size_t>(where)];
  }

  auto move_to(Entry &entry, Where to) & -> void {
    list(to).splice(list(to).end(), list(entry.where), entry.pos);
    entry.where = to;
    record_list_remove();
    record_list_insert();
  }

  auto forget(Where where) & -> void {
    auto &from = list(where);
    index_.erase(from.front());
    from.pop_front();
    record_list_remove();
  }

  auto insert(std::string_view id) & -> void {
    auto &t1 = list(Where::T1);
    t1.emplace_back(id);
    try {
      index_.emplace(t1.back(), Entry{Where::T1, std::prev(t1.end())});
    } catch (...) {
      t1.pop_back();
      throw;
    }
    record_list_insert();
  }

  auto replace(bool requested_in_b2) & -> void {
    const auto t1_size = static_cast<double>(items(Where::T1).size());
    const bool from_t1 = t1_size > 0 && (t1_size > target_ ||
                                         (requested_in_b2 && t1_size == target_));
    const Where from = from_t1 ? Where::T1 : Where::T2;
    move_to(index_.at(list(from).front()), from_t1 ? Where::B1 : Where::B2);
    record_eviction();
  }

  auto on_ghost(Entry &entry) & -> void {
    const auto b1 = static_cast<double>(items(Where::B1).size());
    const auto b2 = static_cast<double>(items(Where::B2).size());
    const bool in_b2 = entry.where == Where::B2;
    if (in_b2)
      target_ = std::max(0.0, target_ - std::max(b1 / b2, 1.0));
    else
      target_ = std::min(static_cast<double>(capacity_),
                         target_ + std::max(b2 / b1, 1.0));
    record_metadata_write();
    replace(in_b2);
    move_to(entry, Where::T2);
  }

  auto on_new(std::string_view id) & -> void {
    const std::size_t t1 = items(Where::T1).size();
    const std::size_t l1 = t1 + items(Where::B1).size();
    const std::size_t total = l1 + items(Where::T2).size() + items(Where::B2).size();
    if (l1 == capacity_) {
      if (t1 < capacity_) {
        forget(Where::B1);
        replace(false);
      } else {
        forget(Where::T1);
        record_eviction();
      }
    } else if (total >= capacity_) {
      if (total == 2 * capacity_)
        forget(Where::B2);
      replace(false);
    }
    insert(id);
  }

  auto check_invariants() const & -> void {
    const std::size_t t1 = items(Where::T1).size();
    const std::size_t l1 = t1 + items(Where::B1).size();
    const std::size_t total = l1 + items(Where::T2).size() + items(Where::B2).size();
    if (t1 + items(Where::T2).size() > capacity_ || l1 > capacity_ ||
        total > 2 * capacity_ || index_.size() != total || target_ < 0.0 ||
        target_ > static_cast<double>(capacity_))
      throw std::logic_error("ARC invariant violated");
  }

  std::size_t capacity_;
  double target_ = 0.0;
  std::array<List, 4> lists_;
  std::unordered_map<std::string_view, Entry> index_;
};
