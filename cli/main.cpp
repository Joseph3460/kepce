// kepce-cli: indirme motorunun komut satırı arayüzü.
#include <unistd.h>

#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "engine.h"

using namespace kepce;
namespace fs = std::filesystem;

namespace {

constexpr const char* kUsage =
    "Kullanım: kepce-cli [seçenekler] URL...\n"
    "          kepce-cli --resume | --restart | --clear\n\n"
    "  -d KLASÖR       İndirme klasörü (varsayılan: bulunulan klasör)\n"
    "  -o AD           Dosya adı (yalnızca tek URL ile)\n"
    "  -n SAYI         Dosya başına bağlantı, 1-32 (varsayılan: 8)\n"
    "  --limit HIZ     Toplam hız sınırı: 500K, 5M, 1G (saniyede)\n"
    "  --resume        Yarım kalan indirmeleri sürdürür\n"
    "  --restart       --resume gibi; değişmiş veya bozulmuş olanları baştan indirir\n"
    "  --clear         Yarım kalanları ve geçici dosyalarını siler\n"
    "  --db YOL        Kayıt dosyası\n"
    "  -h, --help      Bu yardım\n"
    "  --version       Sürüm\n";

volatile std::sig_atomic_t interrupted = 0;

struct Arguments {
  DownloadRequest request;
  std::vector<std::string> urls;
  int64_t limit = 0;
  bool resume = false, restart = false, clear = false;
  fs::path db;
};

struct UsageError {
  std::string message;
};

int64_t parseSize(const std::string& s) {
  int64_t n = 0;
  const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
  const std::string unit(end, s.data() + s.size());
  int shift = 0;
  if (unit == "K" || unit == "k") shift = 10;
  else if (unit == "M" || unit == "m") shift = 20;
  else if (unit == "G" || unit == "g") shift = 30;
  else if (!unit.empty()) shift = -1;
  if (ec != std::errc() || n <= 0 || shift < 0 || n > (INT64_MAX >> shift)) throw UsageError{"Geçersiz hız sınırı: " + s};
  return n << shift;
}

fs::path defaultDatabase() {
  if (const char* state = std::getenv("XDG_STATE_HOME"); state && *state) return fs::path(state) / "kepce/cli.db";
  const char* home = std::getenv("HOME");
  return fs::path(home ? home : ".") / ".local/state/kepce/cli.db";
}

Arguments parse(int argc, char** argv) {
  Arguments a;
  a.request.dir = fs::current_path();
  a.db = defaultDatabase();
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto value = [&]() -> std::string {
      if (i + 1 >= argc) throw UsageError{arg + " bir değer ister"};
      return argv[++i];
    };
    if (arg == "-h" || arg == "--help") {
      std::cout << kUsage;
      std::exit(0);
    } else if (arg == "--version") {
      std::cout << "kepce-cli " KEPCE_VERSION "\n";
      std::exit(0);
    } else if (arg == "-d") {
      a.request.dir = fs::absolute(value());
    } else if (arg == "-o") {
      a.request.filename = value();
    } else if (arg == "-n") {
      const std::string v = value();
      const auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), a.request.connections);
      if (ec != std::errc() || end != v.data() + v.size() || a.request.connections < 1 || a.request.connections > 32)
        throw UsageError{"Bağlantı sayısı 1 ile 32 arasında olmalı"};
    } else if (arg == "--limit") {
      a.limit = parseSize(value());
    } else if (arg == "--db") {
      a.db = value();
    } else if (arg == "--resume") {
      a.resume = true;
    } else if (arg == "--restart") {
      a.resume = a.restart = true;
    } else if (arg == "--clear") {
      a.clear = true;
    } else if (arg.starts_with("-")) {
      throw UsageError{"Bilinmeyen seçenek: " + arg};
    } else {
      a.urls.push_back(arg);
    }
  }
  if (a.clear && (a.resume || !a.urls.empty())) throw UsageError{"--clear tek başına kullanılır"};
  if (a.urls.empty() && !a.resume && !a.clear) throw UsageError{"En az bir URL gerekli"};
  if (a.urls.size() > 1 && !a.request.filename.empty()) throw UsageError{"-o yalnızca tek URL ile kullanılır"};
  return a;
}

std::string sizeText(double bytes) {
  const char* units[] = {"B", "KB", "MB", "GB", "TB"};
  int u = 0;
  while (bytes >= 1024 && u < 4) bytes /= 1024, ++u;
  char text[32];
  std::snprintf(text, sizeof text, u && bytes < 10 ? "%.1f %s" : "%.0f %s", bytes, units[u]);
  return text;
}

std::string timeText(int64_t s) {
  if (s < 60) return std::to_string(s) + " sn";
  if (s < 3600) return std::to_string(s / 60) + " dk " + std::to_string(s % 60) + " sn";
  return std::to_string(s / 3600) + " sa " + std::to_string(s % 3600 / 60) + " dk";
}

std::string errorText(const DownloadInfo& i) {
  const std::string code = " (" + std::to_string(i.httpStatus) + ")";
  switch (i.error) {
    case ErrorCode::HttpStatus:
      if (i.httpStatus == 404) return "Dosya bulunamadı" + code;
      if (i.httpStatus == 410) return "Dosya artık yok" + code;
      if (i.httpStatus == 401 || i.httpStatus == 403) return "Sunucu izin vermedi, linkin süresi dolmuş olabilir" + code;
      if (i.httpStatus == 429) return "Sunucu çok fazla istek aldığını söylüyor" + code;
      return "Sunucu hatası" + code;
    case ErrorCode::RemoteChanged: return "Dosya sunucuda değişmiş. Baştan indirmek için: kepce-cli --restart";
    case ErrorCode::DiskFull: return "Diskte yeterli yer yok";
    case ErrorCode::FileError: return "Dosyaya yazılamadı veya yarım dosya bulunamadı. Baştan indirmek için: kepce-cli --restart";
    case ErrorCode::InvalidUrl: return "Geçersiz adres (yalnızca http ve https)";
    case ErrorCode::BadResponse: return "Sunucu hatalı yanıt verdi";
    default: return "Bağlantı kurulamadı veya koptu";
  }
}

void drawProgress(const std::vector<DownloadInfo>& infos, const std::set<int64_t>& waiting) {
  int64_t size = 0, done = 0;
  double speed = 0;
  bool known = true;
  for (const auto& i : infos) {
    if (!waiting.contains(i.id)) continue;
    known = known && i.size >= 0;
    size += i.size;
    done += i.downloaded;
    speed += i.bytesPerSec;
  }
  std::string line = known && size > 0 ? "%" + std::to_string(static_cast<int>(100.0 * done / size)) : sizeText(done) + " indi";
  line += " · " + sizeText(speed) + "/sn";
  if (known && speed > 1) line += " · " + timeText(static_cast<int64_t>((size - done) / speed)) + " kaldı";
  std::cout << "\r\033[K" << line << std::flush;
}

int run(const Arguments& a) {
  EngineOptions options;
  options.dbPath = a.db;
  Engine engine(options);
  engine.setRateLimit(a.limit);

  if (a.clear) {
    int count = 0;
    for (const auto& i : engine.list()) {
      if (i.state == State::Finished) continue;
      engine.remove(i.id, true);
      ++count;
    }
    std::cout << count << " yarım indirme silindi\n";
    return 0;
  }

  std::set<int64_t> waiting;
  if (a.resume) {
    for (const auto& i : engine.list()) {
      if (i.state == State::Finished) continue;
      waiting.insert(i.id);
      const bool damaged = i.error == ErrorCode::RemoteChanged || i.error == ErrorCode::FileError;
      if (a.restart && i.state == State::Error && damaged) engine.restart(i.id);
      else engine.resume(i.id);
    }
    if (waiting.empty() && a.urls.empty()) std::cout << "Yarım kalan indirme yok\n";
  }
  // Sürdürülen kayıtlar yeniden başlayana kadar eski "Hata" durumları sonuç sayılmasın.
  std::map<int64_t, int> staleRounds;
  for (const auto& i : engine.list())
    if (i.state == State::Error && waiting.contains(i.id)) staleRounds[i.id] = 5;
  for (const auto& url : a.urls) {
    DownloadRequest request = a.request;
    request.url = url;
    waiting.insert(engine.add(std::move(request)));
  }

  const bool terminal = ::isatty(STDOUT_FILENO);
  const char* clear = terminal ? "\r\033[K" : "";
  bool failed = false;
  for (int round = 0; !waiting.empty(); ++round) {
    if (interrupted) {
      std::cout << clear << std::flush;
      std::cerr << "Durduruldu. Sürdürmek için: kepce-cli --resume\n";
      return 130;
    }
    const auto infos = engine.list();
    for (const auto& i : infos) {
      if (!waiting.contains(i.id)) continue;
      if (i.state == State::Finished) {
        std::cout << clear << "Bitti: " << i.finalPath.string() << " (" << sizeText(static_cast<double>(i.size)) << ")"
                  << std::endl;
        engine.remove(i.id, false);
        waiting.erase(i.id);
      } else if (i.state == State::Error) {
        if (const auto s = staleRounds.find(i.id); s != staleRounds.end() && s->second-- > 0) continue;
        std::cout << clear << std::flush;
        std::cerr << "Hata: " << i.url << ": " << errorText(i) << std::endl;
        if (i.downloaded == 0) engine.remove(i.id, true);  // sürdürülecek bir şey yok
        waiting.erase(i.id);
        failed = true;
      }
    }
    if (terminal && !waiting.empty() && round % 5 == 0) drawProgress(infos, waiting);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  return failed ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  Arguments arguments;
  try {
    arguments = parse(argc, argv);
  } catch (const UsageError& e) {
    std::cerr << e.message << "\n\n" << kUsage;
    return 2;
  }
  std::signal(SIGINT, [](int) { interrupted = 1; });
  std::signal(SIGTERM, [](int) { interrupted = 1; });
  try {
    return run(arguments);
  } catch (const std::exception& e) {
    std::cerr << "Hata: " << e.what() << "\n";
    return 1;
  }
}
