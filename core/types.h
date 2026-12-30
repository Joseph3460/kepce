#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace kepce {

// [begin, end) aralığı; pos sıradaki yazılacak bayt.
struct Segment {
  int64_t begin, end, pos;
  bool operator==(const Segment&) const = default;
};

// Değerler veritabanına yazılır; sıraları değiştirilmez.
enum class State { Queued, Scheduled, Downloading, Paused, Finished, Error };
enum class ErrorCode { None, Network, HttpStatus, RemoteChanged, DiskFull, FileError, InvalidUrl, BadResponse };

struct DownloadRequest {
  std::string url;
  std::filesystem::path dir;
  std::string filename, cookie, referer, userAgent;
  int connections = 8;
  bool operator==(const DownloadRequest&) const = default;
};

struct DownloadRecord {
  int64_t id = 0;
  DownloadRequest request;
  std::filesystem::path finalPath;  // boşsa dosya henüz oluşturulmadı
  State state = State::Queued;
  ErrorCode error = ErrorCode::None;
  int httpStatus = 0;
  int64_t size = -1;  // -1: bilinmiyor
  bool resumable = false;
  std::string etag, lastModified, mimeType;
  std::vector<Segment> segments;
  bool operator==(const DownloadRecord&) const = default;
};

}  // namespace kepce
