#include "memhier/hnsw_index.hpp"
#include "memhier/simd_distance.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <queue>
#include <random>

namespace memhier {

struct HnswIndex::Node {
  std::string id;
  std::vector<float> vec;
  Scope scope;
  int level = 0;
  std::vector<std::vector<size_t>> neighbors;  // per level
};

HnswIndex::HnswIndex(HnswConfig config) : config_(config) {
  nodes_.reserve(config.max_elements);
}

HnswIndex::~HnswIndex() = default;

int HnswIndex::random_level() {
  static thread_local std::mt19937 rng{std::random_device{}()};
  std::uniform_real_distribution<float> dist(0.f, 1.f);
  int level = 0;
  while (dist(rng) < 0.5f && level < 16) ++level;
  return level;
}

float HnswIndex::dist(const float* a, const float* b) const {
  return l2_squared(a, b, static_cast<size_t>(config_.dim));
}

void HnswIndex::insert(const std::string& id, const float* vec, const Scope& scope) {
  std::lock_guard lock(mu_);
  auto it = id_to_idx_.find(id);
  if (it != id_to_idx_.end()) {
    size_t idx = it->second;
    id_to_idx_.erase(it);
    nodes_[idx].reset();
    stats_.size = id_to_idx_.size();
  }

  if (nodes_.size() >= config_.max_elements) return;

  auto node = std::make_unique<Node>();
  node->id = id;
  node->vec.assign(vec, vec + config_.dim);
  node->scope = scope;
  node->level = random_level();
  node->neighbors.resize(static_cast<size_t>(node->level + 1));

  size_t idx = nodes_.size();
  nodes_.push_back(std::move(node));
  id_to_idx_[id] = idx;

  if (enter_point_ < 0) {
    enter_point_ = static_cast<int>(idx);
    max_level_ = nodes_[idx]->level;
    stats_.size = nodes_.size();
    return;
  }

  int cur = enter_point_;
  for (int lc = max_level_; lc > nodes_[idx]->level; --lc) {
    auto cands = search_layer(vec, cur, 1, lc, nullptr);
    if (!cands.empty()) cur = cands[0];
  }

  for (int lc = std::min(max_level_, nodes_[idx]->level); lc >= 0; --lc) {
    auto cands = search_layer(vec, cur, config_.ef_construction, lc, nullptr);
    auto& nbrs = nodes_[idx]->neighbors[static_cast<size_t>(lc)];

    std::sort(cands.begin(), cands.end(), [&](int a, int b) {
      return dist(vec, nodes_[static_cast<size_t>(a)]->vec.data()) <
             dist(vec, nodes_[static_cast<size_t>(b)]->vec.data());
    });

    int m = (lc == 0) ? config_.m : config_.m;
    for (int i = 0; i < m && i < static_cast<int>(cands.size()); ++i) {
      size_t nb = static_cast<size_t>(cands[static_cast<size_t>(i)]);
      nbrs.push_back(nb);
      auto& rev = nodes_[nb]->neighbors[static_cast<size_t>(lc)];
      rev.push_back(idx);
      if (static_cast<int>(rev.size()) > m) {
        rev.resize(static_cast<size_t>(m));
      }
    }
    if (!cands.empty()) cur = cands[0];
  }

  if (nodes_[idx]->level > max_level_) {
    max_level_ = nodes_[idx]->level;
    enter_point_ = static_cast<int>(idx);
  }
  stats_.size = nodes_.size();
}

void HnswIndex::remove(const std::string& id) {
  auto it = id_to_idx_.find(id);
  if (it == id_to_idx_.end()) return;
  size_t idx = it->second;
  id_to_idx_.erase(it);
  nodes_[idx].reset();
  stats_.size = id_to_idx_.size();
}

void HnswIndex::clear() {
  nodes_.clear();
  id_to_idx_.clear();
  enter_point_ = -1;
  max_level_ = 0;
  stats_.size = 0;
}

std::vector<int> HnswIndex::search_layer(const float* query, int ep, int ef, int layer,
                                         const Scope* filter) const {
  using Pair = std::pair<float, int>;
  auto cmp = [](const Pair& a, const Pair& b) { return a.first > b.first; };

  std::priority_queue<Pair, std::vector<Pair>, decltype(cmp)> candidates(cmp);
  std::priority_queue<Pair> results;

  float ep_dist = dist(query, nodes_[static_cast<size_t>(ep)]->vec.data());
  candidates.push({ep_dist, ep});
  results.push({ep_dist, ep});

  std::vector<char> visited(nodes_.size(), 0);
  visited[static_cast<size_t>(ep)] = 1;

  while (!candidates.empty()) {
    auto [c_dist, c] = candidates.top();
    candidates.pop();
    if (c_dist > results.top().first) break;

    const auto& nbrs = nodes_[static_cast<size_t>(c)]->neighbors[static_cast<size_t>(layer)];
    for (size_t nb : nbrs) {
      if (!nodes_[nb] || visited[nb]) continue;
      visited[nb] = 1;
      if (filter && !nodes_[nb]->scope.matches(*filter)) continue;

      float d = dist(query, nodes_[nb]->vec.data());
      if (static_cast<int>(results.size()) < ef || d < results.top().first) {
        candidates.push({d, static_cast<int>(nb)});
        results.push({d, static_cast<int>(nb)});
        if (static_cast<int>(results.size()) > ef) results.pop();
      }
    }
  }

  std::vector<int> out;
  while (!results.empty()) {
    out.push_back(results.top().second);
    results.pop();
  }
  std::reverse(out.begin(), out.end());
  return out;
}

std::vector<SearchResult> HnswIndex::search(const float* query, int top_k,
                                            const Scope& filter,
                                            float min_similarity) const {
  auto t0 = std::chrono::steady_clock::now();
  std::lock_guard lock(mu_);

  if (enter_point_ < 0 || !nodes_[static_cast<size_t>(enter_point_)]) {
    stats_.misses++;
    return {};
  }

  int cur = enter_point_;
  for (int lc = max_level_; lc > 0; --lc) {
    auto cands = search_layer(query, cur, 1, lc, &filter);
    if (!cands.empty()) cur = cands[0];
  }

  auto cands = search_layer(query, cur, config_.ef_search, 0, &filter);

  std::vector<SearchResult> results;
  results.reserve(static_cast<size_t>(top_k));
  for (int idx : cands) {
    if (!nodes_[static_cast<size_t>(idx)]) continue;
    float d = dist(query, nodes_[static_cast<size_t>(idx)]->vec.data());
    float sim = distance_to_similarity(d, static_cast<size_t>(config_.dim));
    if (sim < min_similarity) continue;
    SearchResult r;
    r.id = nodes_[static_cast<size_t>(idx)]->id;
    r.content = "";
    r.distance = d;
    r.similarity = sim;
    r.scope = nodes_[static_cast<size_t>(idx)]->scope.level();
    r.tier_hit = 1;
    results.push_back(std::move(r));
    if (static_cast<int>(results.size()) >= top_k) break;
  }

  auto t1 = std::chrono::steady_clock::now();
  stats_.hits++;
  stats_.avg_latency_us = std::chrono::duration<double, std::micro>(t1 - t0).count();
  return results;
}

size_t HnswIndex::size() const {
  std::lock_guard lock(mu_);
  return id_to_idx_.size();
}

TierStats HnswIndex::stats() const {
  std::lock_guard lock(mu_);
  return stats_;
}

}  // namespace memhier
