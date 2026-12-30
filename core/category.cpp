#include "category.h"

#include <algorithm>
#include <array>
#include <utility>

namespace kepce {
namespace {

std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
  return out;
}

constexpr std::pair<Category, std::string_view> kExtensions[] = {
    {Category::Video, " mp4 mkv webm avi mov wmv flv m4v mpg mpeg ts 3gp ogv m2ts vob "},
    {Category::Music, " mp3 flac wav ogg opus m4a aac wma aiff mid midi m4b "},
    {Category::Archive, " zip rar 7z tar gz bz2 xz zst tgz txz tbz2 lz lz4 lzma cab "},
    {Category::Document, " pdf doc docx odt rtf txt md epub mobi azw3 xls xlsx ods csv ppt pptx odp djvu tex "},
    {Category::Program,
     " exe msi deb rpm apk appimage flatpak flatpakref snap iso img dmg pkg jar run sh bin whl "},
};

}  // namespace

Category categoryOf(std::string_view filename, std::string_view mimeType) {
  const size_t dot = filename.rfind('.');
  if (dot != std::string_view::npos && dot + 1 < filename.size()) {
    const std::string wanted = " " + lower(filename.substr(dot + 1)) + " ";
    for (const auto& [category, list] : kExtensions)
      if (list.find(wanted) != std::string_view::npos) return category;
  }
  const std::string mime = lower(mimeType.substr(0, mimeType.find(';')));
  const auto has = [&](std::string_view part) { return mime.find(part) != std::string::npos; };
  if (mime.starts_with("video/")) return Category::Video;
  if (mime.starts_with("audio/")) return Category::Music;
  if (has("zip") || has("x-tar") || has("x-7z") || has("x-rar") || has("vnd.rar") || has("x-xz") || has("zstd"))
    return Category::Archive;
  if (mime == "application/pdf" || has("msword") || has("officedocument") || has("opendocument") || has("epub"))
    return Category::Document;
  if (has("x-msdownload") || has("debian.binary") || has("x-rpm") || has("android.package") || has("iso9660"))
    return Category::Program;
  return Category::Other;
}

std::string categoryName(Category category) {
  static const std::array<std::string, kCategoryCount> names = {"Video", "Müzik", "Arşiv", "Belge", "Program", "Diğer"};
  return names[static_cast<size_t>(category)];
}

}  // namespace kepce
