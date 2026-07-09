#include "memhier/lru_cache.hpp"

#include <cstdio>
#include <string>

int main() {
  memhier::LruCache cache(2);

  memhier::MemoryRecord a;
  a.id = "a";
  a.content = "first";
  memhier::MemoryRecord b;
  b.id = "b";
  b.content = "second";
  memhier::MemoryRecord c;
  c.id = "c";
  c.content = "third";

  cache.put(a);
  cache.put(b);
  auto hit = cache.get("a");
  if (!hit || hit->content != "first") {
    std::fprintf(stderr, "cache get failed\n");
    return 1;
  }

  cache.put(c);  // evicts b (LRU)
  if (cache.get("b")) {
    std::fprintf(stderr, "cache should have evicted b\n");
    return 1;
  }
  if (!cache.get("c")) {
    std::fprintf(stderr, "cache should retain c\n");
    return 1;
  }

  std::printf("test_cache: ok\n");
  return 0;
}
