#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace kepce {

inline constexpr const char* kPartSuffix = ".kepce-part";

// Sunucudan veya kullanıcıdan gelen adı güvenli tek bir dosya adına çevirir.
std::string sanitizeFilename(std::string_view raw);
// Windows'un kabul etmediği adları (a:b, "CON", sonu nokta) düzeltir. sanitizeFilename orada kendisi çağırır.
std::string windowsName(std::string name);
// Content-Disposition başlığından, yoksa adresten ad seçer.
std::string pickFilename(std::string_view contentDisposition, std::string_view url);
// "ad (n).uzantı"; n = 0 ise adın kendisi.
std::string numberedName(const std::string& name, int n);
// Ne kendisi ne de geçici dosyası var olan ilk yol.
std::filesystem::path uniquePath(const std::filesystem::path& dir, const std::string& name);

}  // namespace kepce
