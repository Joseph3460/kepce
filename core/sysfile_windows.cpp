#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>

#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <cerrno>

#include "sysfile.h"

namespace fs = std::filesystem;

namespace kepce::sys {
namespace {

int errnoOf(DWORD error) {
  switch (error) {
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS: return EEXIST;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return ENOENT;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL: return ENOSPC;
    case ERROR_ACCESS_DENIED: return EACCES;
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION: return EBUSY;
    default: return EIO;
  }
}

HANDLE handleOf(int fd) { return reinterpret_cast<HANDLE>(::_get_osfhandle(fd)); }

int openWith(const fs::path& path, DWORD access, DWORD share, DWORD disposition) {
  const HANDLE h = ::CreateFileW(path.c_str(), access, share, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    errno = errnoOf(::GetLastError());
    return -1;
  }
  const int fd = ::_open_osfhandle(reinterpret_cast<intptr_t>(h), _O_BINARY | (access & GENERIC_WRITE ? _O_RDWR : _O_RDONLY));
  if (fd < 0) ::CloseHandle(h);
  return fd;
}

}  // namespace

int open(const fs::path& path, Open mode) {
  return openWith(path, mode == Open::ReadOnly ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE,
                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, mode == Open::CreateNew ? CREATE_NEW : OPEN_EXISTING);
}

void close(int fd) { ::_close(fd); }

int writeAt(int fd, const char* data, size_t n, int64_t offset) {
  while (n > 0) {
    OVERLAPPED at{};
    at.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
    at.OffsetHigh = static_cast<DWORD>(offset >> 32);
    DWORD written = 0;
    if (!::WriteFile(handleOf(fd), data, static_cast<DWORD>(std::min<size_t>(n, 1 << 30)), &written, &at)) return errnoOf(::GetLastError());
    data += written;
    offset += written;
    n -= written;
  }
  return 0;
}

int sync(int fd) { return ::FlushFileBuffers(handleOf(fd)) ? 0 : errnoOf(::GetLastError()); }

int reserve(int fd, int64_t size) {
  // Seyrek işaretlenmezse NTFS, dosyanın sonuna yazılınca aradaki gigabaytları önce sıfırla doldurur.
  DWORD ignored = 0;
  ::DeviceIoControl(handleOf(fd), FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ignored, nullptr);
  FILE_END_OF_FILE_INFO end{};
  end.EndOfFile.QuadPart = size;
  return ::SetFileInformationByHandle(handleOf(fd), FileEndOfFileInfo, &end, sizeof end) ? 0 : errnoOf(::GetLastError());
}

int renameNoReplace(const fs::path& from, const fs::path& to) {
  for (int tries = 0;; ++tries) {
    if (::MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_COPY_ALLOWED)) return 0;
    const DWORD error = ::GetLastError();
    // Virüs tarayıcısı yeni inen dosyayı kısa süre açık tutabilir.
    const bool busy = error == ERROR_SHARING_VIOLATION || error == ERROR_ACCESS_DENIED;
    if (!busy || tries >= 20) return errnoOf(error);
    ::Sleep(100);
  }
}

int lockFile(const fs::path& path) { return openWith(path, GENERIC_READ | GENERIC_WRITE, 0, OPEN_ALWAYS); }

// Kullanıcının AppData klasörünü başka kullanıcılar zaten okuyamaz.
bool createPrivate(const fs::path& path) {
  const int fd = openWith(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_ALWAYS);
  if (fd < 0) return false;
  close(fd);
  return true;
}

// FAT gibi akış desteklemeyen disklerde yazılamaz; indirme yine de tamamlanır.
void markFromInternet(const fs::path& path) {
  const HANDLE h = ::CreateFileW((path.wstring() + L":Zone.Identifier").c_str(), GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  constexpr char text[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
  DWORD written = 0;
  ::WriteFile(h, text, sizeof text - 1, &written, nullptr);
  ::CloseHandle(h);
}

}  // namespace kepce::sys
#endif
