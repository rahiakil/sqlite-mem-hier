#include "memhier/lru_cache.hpp"

#include <utility>

namespace memhier {

LruCache::LruCache(size_t max_entries) : max_entries_(max_entries) {}

std::optional<MemoryRecord> LruCache::get(const std::string& id) {
  std::lock_guard lock(mu_);
  auto it = map_.find(id);
  if (it == map_.end()) {
    stats_.misses++;
    return std::nullopt;
  }
  order_.erase(it->second.second);
  order_.push_front(id);
  it->second.second = order_.begin();
  stats_.hits++;
  return it->second.first;
}

void LruCache::put(MemoryRecord record) {
  std::lock_guard lock(mu_);
  auto it = map_.find(record.id);
  if (it != map_.end()) {
    order_.erase(it->second.second);
    map_.erase(it);
  }
  while (map_.size() >= max_entries_ && !order_.empty()) {
    const std::string& evict = order_.back();
    map_.erase(evict);
    order_.pop_back();
  }
  std::string key = record.id;
  order_.push_front(key);
  map_.emplace(std::move(key), std::make_pair(std::move(record), order_.begin()));
  stats_.size = map_.size();
}

void LruCache::remove(const std::string& id) {
  std::lock_guard lock(mu_);
  auto it = map_.find(id);
  if (it == map_.end()) return;
  order_.erase(it->second.second);
  map_.erase(it);
  stats_.size = map_.size();
}

void LruCache::clear() {
  std::lock_guard lock(mu_);
  map_.clear();
  order_.clear();
  stats_.size = 0;
}

size_t LruCache::size() const {
  std::lock_guard lock(mu_);
  return map_.size();
}

TierStats LruCache::stats() const {
  std::lock_guard lock(mu_);
  return stats_;
}

}  // namespace memhier
