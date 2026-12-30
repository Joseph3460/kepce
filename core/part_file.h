#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

namespace kepce {

// from dosyasını dir içine, var olanın üstüne yazmadan taşır (aynı dosya sisteminde).
std::filesystem::path moveInto(const std::filesystem::path& from, const std::filesystem::path& dir, const std::string& name);

// İndirme sürerken yazılan "ad.kepce-part" dosyası. Hatalar std::system_error olarak atılır.
class PartFile {
 public:
  // size bilinmiyorsa -1. Ad doluysa sıradaki numaralı adı kapar.
  static PartFile create(const std::filesystem::path& dir, const std::string& name, int64_t size);
  static PartFile open(const std::filesystem::path& finalPath);
  PartFile(PartFile&& other) noexcept;
  PartFile& operator=(PartFile&&) = delete;
  ~PartFile();

  void write(int64_t offset, const char* data, size_t n);
  void sync();
  // Asıl adına çevirir (önce sync() çağrılmalı); var olan dosyanın üstüne yazmaz.
  std::filesystem::path finish();
  const std::filesystem::path& finalPath() const { return finalPath_; }
  std::filesystem::path partPath() const;

 private:
  PartFile(int fd, std::filesystem::path finalPath) : fd_(fd), finalPath_(std::move(finalPath)) {}
  int fd_;
  std::filesystem::path finalPath_;
};

}  // namespace kepce
