#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace mesh {
namespace companion {

// A request kind owns one outstanding operation. A newer operation of that
// kind supersedes it, but late or unrelated responses do not consume it.
template <size_t KeySize>
class PendingResponse {
  uint8_t peer[KeySize] = {};
  uint32_t tag = 0;
  bool active = false;

public:
  void clear() { active = false; }
  void expect(const uint8_t* key, uint32_t request_tag) {
    memcpy(peer, key, KeySize);
    tag = request_tag;
    active = true;
  }
  bool take(const uint8_t* key, uint32_t response_tag) {
    if (!active || tag != response_tag || memcmp(peer, key, KeySize) != 0)
      return false;
    active = false;
    return true;
  }
};

} // namespace companion
} // namespace mesh
