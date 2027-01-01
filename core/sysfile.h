#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>

// İşletim sistemine özgü dosya işlemleri. Hata kodları errno değerleridir (0: başarılı).
// Windows'ta dosyalar açıkken de adı değişebilsin ve silinebilsin diye paylaşımlı açılır.
namespace kepce::sys {

enum class Open { CreateNew, Existing, ReadOnly };

int open(const std::filesystem::path& path, Open mode);  // tutamak; başarısızsa -1 ve errno
void close(int fd);
int writeAt(int fd, const char* data, size_t n, int64_t offset);
int sync(int fd);
int reserve(int fd, int64_t size);  // dosyayı bu boya getirir, olabiliyorsa yerini de ayırır
int renameNoReplace(const std::filesystem::path& from, const std::filesystem::path& to);  // hedef varsa EEXIST
int lockFile(const std::filesystem::path& path);        // tek sahipli kilit; alınamazsa -1
bool createPrivate(const std::filesystem::path& path);  // yoksa oluşturur; başka kullanıcılar okuyamaz

// Windows, bu işareti taşıyan programı açmadan önce uyarır (SmartScreen). Linux'ta bir şey yapmaz.
void markFromInternet(const std::filesystem::path& path);

}  // namespace kepce::sys
