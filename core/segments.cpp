#include "segments.h"

#include <algorithm>

namespace kepce {

SegmentMap::SegmentMap(int64_t size) {
  if (size != 0) entries_.push_back({{0, size < 0 ? INT64_MAX : size, 0}});
}

SegmentMap::SegmentMap(std::vector<Segment> saved) {
  for (const Segment& s : saved) entries_.push_back({s});
}

std::optional<int> SegmentMap::claim() {
  Entry* largest = nullptr;
  for (size_t i = 0; i < entries_.size(); ++i) {
    Entry& e = entries_[i];
    const int64_t left = e.segment.end - e.segment.pos;
    if (left == 0) continue;
    if (!e.owned) {
      e.owned = true;
      return static_cast<int>(i);
    }
    if (e.segment.end != INT64_MAX && (!largest || left > largest->segment.end - largest->segment.pos)) largest = &e;
  }
  if (!largest) return std::nullopt;
  Segment& s = largest->segment;
  const int64_t left = s.end - s.pos;
  if (left < kMinSplit) return std::nullopt;
  const int64_t middle = s.pos + left / 2;
  const Segment second{middle, s.end, middle};
  s.end = middle;
  entries_.push_back({second, true});
  return static_cast<int>(entries_.size()) - 1;
}

int SegmentMap::split(int id, int64_t at) {
  Segment& s = entries_[static_cast<size_t>(id)].segment;
  const Segment tail{at, s.end, at};
  s.end = at;
  entries_.push_back({tail});
  return static_cast<int>(entries_.size()) - 1;
}

std::optional<int> SegmentMap::claimNear(int64_t offset) {
  std::vector<int> order;
  for (size_t i = 0; i < entries_.size(); ++i) {
    const Segment& s = entries_[i].segment;
    if (s.end == INT64_MAX) return claim();
    if (s.pos < s.end && s.end > offset) order.push_back(static_cast<int>(i));
  }
  std::ranges::sort(order, {}, [&](int i) { return at(i).begin; });
  for (int id : order) {
    const Segment s = at(id);
    const bool ahead = offset - s.pos >= kMinSplit;  // istenen yer bu parçanın çok ilerisinde
    if (entries_[static_cast<size_t>(id)].owned) {
      const int64_t cut = ahead ? offset : s.pos + kWatchChunk;
      if (s.end - cut < kMinSplit) continue;
      id = split(id, cut);
    } else if (ahead) {
      id = split(id, offset);
    }
    if (at(id).end - at(id).pos > 2 * kWatchChunk) split(id, at(id).pos + kWatchChunk);
    entries_[static_cast<size_t>(id)].owned = true;
    return id;
  }
  return claim();
}

void SegmentMap::release(int id) { entries_[static_cast<size_t>(id)].owned = false; }

int64_t SegmentMap::advance(int id, int64_t n) {
  Segment& s = entries_[static_cast<size_t>(id)].segment;
  const int64_t accepted = std::min(n, s.end - s.pos);
  s.pos += accepted;
  return accepted;
}

void SegmentMap::markEof(int id) {
  Segment& s = entries_[static_cast<size_t>(id)].segment;
  s.end = s.pos;
}

bool SegmentMap::complete() const {
  return std::ranges::all_of(entries_, [](const Entry& e) { return e.segment.pos == e.segment.end; });
}

int64_t SegmentMap::downloaded() const {
  int64_t sum = 0;
  for (const Entry& e : entries_) sum += e.segment.pos - e.segment.begin;
  return sum;
}

std::vector<Segment> SegmentMap::snapshot() const {
  std::vector<Segment> out;
  for (const Entry& e : entries_) out.push_back(e.segment);
  std::ranges::sort(out, {}, &Segment::begin);
  return out;
}

}  // namespace kepce
