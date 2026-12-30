#include "part_file.h"

#include <fcntl.h>
#include <linux/fs.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <system_error>
#include <utility>

#include "filename.h"

namespace fs = std::filesystem;

namespace kepce {
namespace {

[[noreturn]] void fail(int code, const char* what) { throw std::system_error(code, std::generic_category(), what); }

fs::path partOf(const fs::path& finalPath) { return finalPath.string() + kPartSuffix; }

bool nameTaken(const fs::path& p) { return fs::symlink_status(p).type() != fs::file_type::not_found; }

// Hedef varsa EEXIST ile başarısız olur, asla üstüne yazmaz.
int renameWithoutReplace(const fs::path& from, const fs::path& to) {
  if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) return 0;
  if (errno != EINVAL && errno != ENOSYS) return errno;
  // Bazı dosya sistemleri RENAME_NOREPLACE bilmez; link() da var olan adı ezmez.
  if (::link(from.c_str(), to.c_str()) == 0) {
    ::unlink(from.c_str());
    return 0;
  }
  if (errno != EPERM && errno != EOPNOTSUPP) return errno;
  if (nameTaken(to)) return EEXIST;
  return ::rename(from.c_str(), to.c_str()) == 0 ? 0 : errno;
}

}  // namespace

PartFile PartFile::create(const fs::path& dir, const std::string& name, int64_t size) {
  fs::create_directories(dir);
  struct statvfs vfs{};
  if (size > 0 && ::statvfs(dir.c_str(), &vfs) == 0 &&
      static_cast<uint64_t>(size) / vfs.f_frsize >= static_cast<uint64_t>(vfs.f_bavail))
    fail(ENOSPC, "diskte yer yok");

  for (int n = 0;; ++n) {
    const fs::path target = dir / numberedName(name, n);
    if (nameTaken(target)) continue;
    const int fd = ::open(partOf(target).c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) {
      if (errno == EEXIST) continue;
      fail(errno, "geçici dosya oluşturulamadı");
    }
    PartFile file(fd, target);
    if (size > 0) {
      int error = ::fallocate(fd, 0, 0, size) == 0 ? 0 : errno;
      if (error == EOPNOTSUPP) error = ::ftruncate(fd, size) == 0 ? 0 : errno;
      if (error) {
        ::unlink(file.partPath().c_str());
        fail(error, "dosyaya yer ayrılamadı");
      }
    }
    return file;
  }
}

PartFile PartFile::open(const fs::path& finalPath) {
  const int fd = ::open(partOf(finalPath).c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) fail(errno, "geçici dosya açılamadı");
  return PartFile(fd, finalPath);
}

PartFile::PartFile(PartFile&& other) noexcept
    : fd_(std::exchange(other.fd_, -1)), finalPath_(std::move(other.finalPath_)) {}

PartFile::~PartFile() {
  if (fd_ >= 0) ::close(fd_);
}

fs::path PartFile::partPath() const { return partOf(finalPath_); }

void PartFile::write(int64_t offset, const char* data, size_t n) {
  while (n > 0) {
    const ssize_t written = ::pwrite(fd_, data, n, offset);
    if (written < 0) {
      if (errno == EINTR) continue;
      fail(errno, "dosyaya yazılamadı");
    }
    data += written;
    offset += written;
    n -= static_cast<size_t>(written);
  }
}

void PartFile::sync() {
  if (::fsync(fd_) != 0) fail(errno, "dosya diske yazılamadı");
}

fs::path PartFile::finish() {
  finalPath_ = moveInto(partPath(), finalPath_.parent_path(), finalPath_.filename().string());
  return finalPath_;
}

fs::path moveInto(const fs::path& from, const fs::path& dir, const std::string& name) {
  for (int n = 0;; ++n) {
    const fs::path target = dir / numberedName(name, n);
    const int error = renameWithoutReplace(from, target);
    if (error == EEXIST) continue;
    if (error) fail(error, "dosya asıl adına çevrilemedi");
    return target;
  }
}

}  // namespace kepce
