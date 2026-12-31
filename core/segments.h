#pragma once
#include <optional>
#include <vector>

#include "types.h"

namespace kepce {

// Dosyanın hangi parçasını hangi bağlantının indirdiğini tutar.
class SegmentMap {
 public:
  static constexpr int64_t kMinSplit = 1 << 20;

  explicit SegmentMap(int64_t size);  // -1: boyut bilinmiyor, bölünmez
  explicit SegmentMap(std::vector<Segment> saved);

  // Önce sahipsiz yarım parçayı verir, yoksa kalanı en büyük parçayı böler.
  std::optional<int> claim();
  // İzlenen yere yakın çalışır: offset'ten sonraki ilk sahipsiz yeri en çok kWatchChunk'lık
  // parçalarla verir; ileride iş kalmadıysa claim() gibi davranır.
  static constexpr int64_t kWatchChunk = 4 << 20;
  std::optional<int> claimNear(int64_t offset);
  void release(int id);
  // n baytı işler; parçanın sonunu aşan kısım kabul edilmez.
  int64_t advance(int id, int64_t n);
  void markEof(int id);  // yalnızca boyut bilinmiyorken
  const Segment& at(int id) const { return entries_[static_cast<size_t>(id)].segment; }
  bool complete() const;
  int64_t downloaded() const;
  std::vector<Segment> snapshot() const;  // begin sırasıyla

 private:
  struct Entry {
    Segment segment;
    bool owned = false;
  };
  int split(int id, int64_t at);  // [at, end) sahipsiz yeni parça olur
  std::vector<Entry> entries_;
};

}  // namespace kepce
