#include "part_file.h"

#include <cerrno>
#include <system_error>
#include <utility>

#include "filename.h"
#include "sysfile.h"

namespace fs = std::filesystem;

namespace kepce {
namespace {

[[noreturn]] void fail(int code, const char* what) { throw std::system_error(code, std::generic_category(), what); }

fs::path partOf(const fs::path& finalPath) { return finalPath.string() + kPartSuffix; }

bool nameTaken(const fs::path& p) { return fs::symlink_status(p).type() != fs::file_type::not_found; }

}  // namespace

PartFile PartFile::create(const fs::path& dir, const std::string& name, int64_t size) {
  fs::create_directories(dir);
  std::error_code unknown;
  const auto space = fs::space(dir, unknown);
  if (size > 0 && !unknown && static_cast<uint64_t>(size) >= space.available) fail(ENOSPC, "diskte yer yok");

  for (int n = 0;; ++n) {
    const fs::path target = dir / numberedName(name, n);
    if (nameTaken(target)) continue;
    const int fd = sys::open(partOf(target), sys::Open::CreateNew);
    if (fd < 0) {
      if (errno == EEXIST) continue;
      fail(errno, "geçici dosya oluşturulamadı");
    }
    PartFile file(fd, target);
    if (size > 0) {
      if (const int error = sys::reserve(fd, size)) {
        fs::remove(file.partPath(), unknown);
        fail(error, "dosyaya yer ayrılamadı");
      }
    }
    return file;
  }
}

PartFile PartFile::open(const fs::path& finalPath) {
  const int fd = sys::open(partOf(finalPath), sys::Open::Existing);
  if (fd < 0) fail(errno, "geçici dosya açılamadı");
  return PartFile(fd, finalPath);
}

PartFile::PartFile(PartFile&& other) noexcept
    : fd_(std::exchange(other.fd_, -1)), finalPath_(std::move(other.finalPath_)) {}

PartFile::~PartFile() {
  if (fd_ >= 0) sys::close(fd_);
}

fs::path PartFile::partPath() const { return partOf(finalPath_); }

void PartFile::write(int64_t offset, const char* data, size_t n) {
  if (const int error = sys::writeAt(fd_, data, n, offset)) fail(error, "dosyaya yazılamadı");
}

void PartFile::sync() {
  if (const int error = sys::sync(fd_)) fail(error, "dosya diske yazılamadı");
}

fs::path PartFile::finish() {
  sys::markFromInternet(partPath());  // işaret ad değişince de kalır
  finalPath_ = moveInto(partPath(), finalPath_.parent_path(), finalPath_.filename().string());
  return finalPath_;
}

fs::path moveInto(const fs::path& from, const fs::path& dir, const std::string& name) {
  for (int n = 0;; ++n) {
    const fs::path target = dir / numberedName(name, n);
    const int error = sys::renameNoReplace(from, target);
    if (error == EEXIST) continue;
    if (error) fail(error, "dosya asıl adına çevrilemedi");
    return target;
  }
}

}  // namespace kepce
