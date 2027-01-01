#ifndef _WIN32
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

#include "sysfile.h"

namespace fs = std::filesystem;

namespace kepce::sys {

int open(const fs::path& path, Open mode) {
  const int flags = mode == Open::CreateNew ? O_RDWR | O_CREAT | O_EXCL : mode == Open::Existing ? O_RDWR : O_RDONLY;
  return ::open(path.c_str(), flags | O_CLOEXEC, 0644);
}

void close(int fd) { ::close(fd); }

int writeAt(int fd, const char* data, size_t n, int64_t offset) {
  while (n > 0) {
    const ssize_t written = ::pwrite(fd, data, n, offset);
    if (written < 0) {
      if (errno == EINTR) continue;
      return errno;
    }
    data += written;
    offset += written;
    n -= static_cast<size_t>(written);
  }
  return 0;
}

int sync(int fd) { return ::fsync(fd) == 0 ? 0 : errno; }

int reserve(int fd, int64_t size) {
  if (::fallocate(fd, 0, 0, size) == 0) return 0;
  if (errno != EOPNOTSUPP) return errno;
  return ::ftruncate(fd, size) == 0 ? 0 : errno;
}

int renameNoReplace(const fs::path& from, const fs::path& to) {
  if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) return 0;
  if (errno != EINVAL && errno != ENOSYS) return errno;
  // Bazı dosya sistemleri RENAME_NOREPLACE bilmez; link() da var olan adı ezmez.
  if (::link(from.c_str(), to.c_str()) == 0) {
    ::unlink(from.c_str());
    return 0;
  }
  if (errno != EPERM && errno != EOPNOTSUPP) return errno;
  if (fs::symlink_status(to).type() != fs::file_type::not_found) return EEXIST;
  return ::rename(from.c_str(), to.c_str()) == 0 ? 0 : errno;
}

int lockFile(const fs::path& path) {
  const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) return -1;
  if (::flock(fd, LOCK_EX | LOCK_NB) == 0) return fd;
  ::close(fd);
  return -1;
}

bool createPrivate(const fs::path& path) {
  const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  ::fchmod(fd, 0600);
  ::close(fd);
  return true;
}

void markFromInternet(const fs::path&) {}

}  // namespace kepce::sys
#endif
