#pragma once

#include "memhier/types.hpp"

#include <list>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace memhier {

// L0 hot cache — thread-safe LRU keyed by memory id.
class LruCache {
 public:
  explicit LruCache(size_t max_entries);

  std::optional<MemoryRecord> get(const std::string& id);
  void put(MemoryRecord record);
  void remove(const std::string& id);
  void clear();

  size_t size() const;
  TierStats stats() const;

 private:
  size_t max_entries_;
  mutable std::mutex mu_;
  TierStats stats_;

  std::list<std::string> order_;
  std::unordered_map<std::string, std::pair<MemoryRecord, std::list<std::string>::iterator>>
      map_;
};

}  // namespace memhier
