#include "filename.h"

#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

namespace kepce {
namespace {

constexpr const char* kFallback = "indirme";
// 255 bayt sınırından " (999)" ve ".kepce-part" için yer ayrılır.
#ifdef _WIN32
constexpr size_t kMaxName = 150;  // bütün yol 260 karakteri geçmemeli
#else
constexpr size_t kMaxName = 235;
#endif
constexpr size_t kMaxExtension = 16;

std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return s;
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string percentDecode(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0) {
      out += static_cast<char>(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
}

// i konumundaki geçerli UTF-8 karakterinin uzunluğu; geçersizse 0.
size_t utf8Length(std::string_view s, size_t i) {
  const auto b = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
  size_t n;
  uint32_t cp;
  if (b(i) < 0x80) return 1;
  if ((b(i) & 0xE0) == 0xC0) n = 2, cp = b(i) & 0x1F;
  else if ((b(i) & 0xF0) == 0xE0) n = 3, cp = b(i) & 0x0F;
  else if ((b(i) & 0xF8) == 0xF0) n = 4, cp = b(i) & 0x07;
  else return 0;
  if (i + n > s.size()) return 0;
  for (size_t k = 1; k < n; ++k) {
    if ((b(i + k) & 0xC0) != 0x80) return 0;
    cp = (cp << 6) | (b(i + k) & 0x3F);
  }
  constexpr uint32_t kMin[] = {0, 0, 0x80, 0x800, 0x10000};
  if (cp < kMin[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
  return n;
}

// Uzantının başladığı yer; uzantı yoksa name.size().
size_t extensionStart(const std::string& name) {
  const size_t dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0 || name.size() - dot > kMaxExtension) return name.size();
  if (dot > 4 && lower(std::string_view(name).substr(dot - 4, 4)) == ".tar") return dot - 4;
  return dot;
}

std::string decodeExtended(std::string_view v) {
  const size_t a = v.find('\'');
  const size_t b = a == std::string_view::npos ? a : v.find('\'', a + 1);
  if (b == std::string_view::npos) return {};
  const std::string bytes = percentDecode(v.substr(b + 1));
  if (lower(v.substr(0, a)) != "iso-8859-1") return bytes;
  std::string out;
  for (unsigned char c : bytes) {
    if (c < 0x80) out += static_cast<char>(c);
    else out += {static_cast<char>(0xC0 | (c >> 6)), static_cast<char>(0x80 | (c & 0x3F))};
  }
  return out;
}

std::string fromDisposition(std::string_view h) {
  std::string plain, extended;
  size_t i = h.find(';');
  while (i < h.size()) {
    ++i;
    const size_t eq = h.find_first_of("=;", i);
    if (eq == std::string_view::npos) break;
    if (h[eq] == ';') { i = eq; continue; }
    const std::string key = lower(trim(h.substr(i, eq - i)));
    i = eq + 1;
    while (i < h.size() && h[i] == ' ') ++i;
    std::string value;
    if (i < h.size() && h[i] == '"') {
      for (++i; i < h.size() && h[i] != '"'; ++i) {
        if (h[i] == '\\' && i + 1 < h.size()) ++i;
        value += h[i];
      }
      i = h.find(';', i);
    } else {
      const size_t end = std::min(h.find(';', i), h.size());
      value = trim(h.substr(i, end - i));
      i = end;
    }
    if (key == "filename") plain = value;
    if (key == "filename*") extended = decodeExtended(value);
  }
  return extended.empty() ? plain : extended;
}

std::string fromUrl(std::string_view url) {
  url = url.substr(0, url.find_first_of("?#"));
  const size_t scheme = url.find("://");
  if (scheme != std::string_view::npos) url.remove_prefix(scheme + 3);
  const size_t slash = url.rfind('/');
  return slash == std::string_view::npos ? std::string() : percentDecode(url.substr(slash + 1));
}

}  // namespace

std::string sanitizeFilename(std::string_view raw) {
  const size_t slash = raw.find_last_of("/\\");
  if (slash != std::string_view::npos) raw.remove_prefix(slash + 1);

  std::string name;
  for (size_t i = 0; i < raw.size();) {
    const size_t n = utf8Length(raw, i);
    if (n == 0) { name += '_'; ++i; continue; }
    const auto c = static_cast<unsigned char>(raw[i]);
    if (n > 1 || (c >= 0x20 && c != 0x7F)) name.append(raw.substr(i, n));
    i += n;
  }
  name = std::string(trim(name));
  if (name.empty() || name == "." || name == "..") return kFallback;

  if (name.size() > kMaxName) {
    const std::string ext = name.substr(extensionStart(name));
    size_t keep = kMaxName - ext.size();
    while (keep > 0 && (static_cast<unsigned char>(name[keep]) & 0xC0) == 0x80) --keep;
    name = name.substr(0, keep) + ext;
  }
#ifdef _WIN32
  return windowsName(name);
#else
  return name;
#endif
}

std::string windowsName(std::string name) {
  for (char& c : name)
    if (std::string_view("<>:\"|?*").find(c) != std::string_view::npos) c = '_';
  while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
  if (name.empty()) return kFallback;
  const std::string stem = lower(name.substr(0, name.find('.')));
  const bool numbered = stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && stem[3] >= '1' && stem[3] <= '9';
  if (numbered || stem == "con" || stem == "prn" || stem == "aux" || stem == "nul") name.insert(0, "_");
  return name;
}

std::string pickFilename(std::string_view contentDisposition, std::string_view url) {
  const std::string name = fromDisposition(contentDisposition);
  return sanitizeFilename(name.empty() ? fromUrl(url) : name);
}

std::string numberedName(const std::string& name, int n) {
  if (n == 0) return name;
  const size_t ext = extensionStart(name);
  return name.substr(0, ext) + " (" + std::to_string(n) + ")" + name.substr(ext);
}

fs::path uniquePath(const fs::path& dir, const std::string& name) {
  for (int n = 0;; ++n) {
    const fs::path candidate = dir / numberedName(name, n);
    const auto exists = [](const fs::path& p) { return fs::symlink_status(p).type() != fs::file_type::not_found; };
    if (!exists(candidate) && !exists(candidate.string() + kPartSuffix)) return candidate;
  }
}

}  // namespace kepce
