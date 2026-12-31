#include "text.h"

#include <algorithm>
#include <cstdio>

namespace kepce {

std::string sizeText(double bytes) {
  const char* units[] = {"B", "KB", "MB", "GB", "TB"};
  int u = 0;
  while (bytes >= 1024 && u < 4) bytes /= 1024, ++u;
  char text[32];
  std::snprintf(text, sizeof text, u && bytes < 10 ? "%.1f %s" : "%.0f %s", bytes, units[u]);
  // Arayüz Türkçe; ondalık ayırıcı sistemin diline göre değişmesin.
  std::string out = text;
  std::ranges::replace(out, '.', ',');
  return out;
}

std::string timeText(int64_t s) {
  if (s < 60) return std::to_string(s) + " sn";
  if (s < 3600) return std::to_string(s / 60) + " dk " + std::to_string(s % 60) + " sn";
  return std::to_string(s / 3600) + " sa " + std::to_string(s % 3600 / 60) + " dk";
}

std::string errorText(ErrorCode error, int httpStatus) {
  const std::string code = " (" + std::to_string(httpStatus) + ")";
  switch (error) {
    case ErrorCode::HttpStatus:
      if (httpStatus == 404) return "Dosya bulunamadı" + code;
      if (httpStatus == 410) return "Dosya artık yok" + code;
      if (httpStatus == 401 || httpStatus == 403) return "Sunucu izin vermedi, linkin süresi dolmuş olabilir" + code;
      if (httpStatus == 429) return "Sunucu çok fazla istek aldığını söylüyor" + code;
      return "Sunucu hatası" + code;
    case ErrorCode::RemoteChanged: return "Dosya sunucuda değişmiş";
    case ErrorCode::DiskFull: return "Diskte yeterli yer yok";
    case ErrorCode::FileError: return "Dosyaya yazılamadı veya yarım dosya bulunamadı";
    case ErrorCode::InvalidUrl: return "Geçersiz adres (yalnızca http ve https)";
    case ErrorCode::BadResponse: return "Sunucu hatalı yanıt verdi";
    default: return "Bağlantı kurulamadı veya koptu";
  }
}

}  // namespace kepce
