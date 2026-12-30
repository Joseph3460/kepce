#pragma once
#include <string>
#include <string_view>

namespace kepce {

enum class Category { Video, Music, Archive, Document, Program, Other };
inline constexpr int kCategoryCount = 6;

// Önce uzantıya, tanınmazsa MIME türüne bakar.
Category categoryOf(std::string_view filename, std::string_view mimeType = {});
// Klasör ve menü adı: "Video", "Müzik"...
std::string categoryName(Category category);

}  // namespace kepce
