#pragma once

#include <cstddef>

class BaseWebCache;

inline constexpr char binary_csv_header[] =
    "capacity,requests,hits,misses,list_inserts,list_removes,scanned,"
    "metadata_writes,evictions";

auto replay_binary(const char *path, std::size_t capacity, BaseWebCache &cache)
    -> void;
