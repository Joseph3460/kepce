#include "http_headers.h"

#include <curl/curl.h>

#include <algorithm>
#include <charconv>

namespace kepce {
namespace {

// Baştaki rakamları okur ve tüketir; işaret ve taşma kabul edilmez.
std::optional<int64_t> takeNumber(std::string_view& s) {
  if (s.empty() || s.front() < '0' || s.front() > '9') return std::nullopt;
  int64_t n = 0;
  const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
  if (ec != std::errc()) return std::nullopt;
  s.remove_prefix(static_cast<size_t>(ptr - s.data()));
  return n;
}

bool takeChar(std::string_view& s, char c) {
  if (s.empty() || s.front() != c) return false;
  s.remove_prefix(1);
  return true;
}

}  // namespace

std::optional<ContentRange> parseContentRange(std::string_view s) {
  if (!s.starts_with("bytes ")) return std::nullopt;
  s.remove_prefix(6);
  const auto first = takeNumber(s);
  if (!first || !takeChar(s, '-')) return std::nullopt;
  const auto last = takeNumber(s);
  if (!last || *last < *first || *last == INT64_MAX || !takeChar(s, '/')) return std::nullopt;
  if (s == "*") return ContentRange{*first, *last + 1, -1};
  const auto total = takeNumber(s);
  if (!total || !s.empty() || *last >= *total) return std::nullopt;
  return ContentRange{*first, *last + 1, *total};
}

std::optional<std::chrono::seconds> parseRetryAfter(std::string_view s, std::time_t now) {
  int64_t wait;
  std::string_view rest = s;
  if (const auto n = takeNumber(rest); n && rest.empty()) {
    wait = *n;
  } else {
    const std::time_t when = curl_getdate(std::string(s).c_str(), nullptr);
    if (when == -1) return std::nullopt;
    wait = when - now;
  }
  return std::chrono::seconds(std::clamp<int64_t>(wait, 0, 300));
}

std::string ifRangeValue(std::string_view etag, std::string_view lastModified) {
  return std::string(etag.starts_with('"') ? etag : lastModified);
}

}  // namespace kepce
