#pragma once
#include <cstdint>

namespace kepce {

// [begin, end) aralığı; pos sıradaki yazılacak bayt.
struct Segment {
  int64_t begin, end, pos;
  bool operator==(const Segment&) const = default;
};

}  // namespace kepce
