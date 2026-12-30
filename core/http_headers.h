#pragma once
#include <chrono>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>

namespace kepce {

struct ContentRange {
  int64_t begin, end, total;  // end hariç; total bilinmiyorsa -1
};

std::optional<ContentRange> parseContentRange(std::string_view value);
// Saniye veya HTTP tarihi; sonuç 0–300 sn arasına sıkıştırılır.
std::optional<std::chrono::seconds> parseRetryAfter(std::string_view value, std::time_t now);
// If-Range yalnızca güçlü ETag kabul eder; yoksa tarih, o da yoksa boş.
std::string ifRangeValue(std::string_view etag, std::string_view lastModified);

}  // namespace kepce
