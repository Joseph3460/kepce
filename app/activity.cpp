#include "activity.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#ifdef _WIN32
#include <QSettings>
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

ActivityWatcher::ActivityWatcher(QObject* parent) : QObject(parent) {
  timer_.setInterval(3000);
  connect(&timer_, &QTimer::timeout, this, &ActivityWatcher::check);
  connect(&pactl_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
    const QByteArray out = pactl_.readAllStandardOutput();
    if (timer_.isActive()) emit checked(status == QProcess::NormalExit && code == 0 && usesMicrophone(out) ? Call : None);
  });
  connect(&pactl_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
    if (e == QProcess::FailedToStart && timer_.isActive()) emit checked(None);  // pactl kurulu değil
  });
}

ActivityWatcher::~ActivityWatcher() {
  pactl_.disconnect(this);
  if (pactl_.state() == QProcess::NotRunning) return;
  pactl_.kill();
  pactl_.waitForFinished(500);
}

void ActivityWatcher::setActive(bool active) {
  if (active == timer_.isActive()) return;
  if (!active) return timer_.stop();
  timer_.start();
  check();
}

void ActivityWatcher::check() {
  if (gameRunning()) {
    emit checked(Game);
    return;
  }
#ifdef _WIN32
  emit checked(microphoneInUse() ? Call : None);
#else
  if (pactl_.state() == QProcess::NotRunning) pactl_.start("pactl", {"-f", "json", "list", "source-outputs"}, QIODevice::ReadOnly);
#endif
}

#ifdef _WIN32
// Windows, mikrofonu kullanan her uygulamanın başlama ve bitiş zamanını yazar; bitişi 0 olan hâlâ kullanıyordur.
bool ActivityWatcher::microphoneInUse() {
  const QString root = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone";
  for (const QString& key : {root, root + "\\NonPackaged"}) {
    QSettings apps(key, QSettings::NativeFormat);
    for (const QString& app : apps.childGroups()) {
      const QVariant stop = apps.value(app + "/LastUsedTimeStop");
      if (stop.isValid() && stop.toULongLong() == 0) return true;
    }
  }
  return false;
}
#endif

bool ActivityWatcher::isGame(const QStringList& args) {
  if (args.isEmpty()) return false;
  // Steam her oyunu "reaper SteamLaunch AppId=N -- ..." altında çalıştırır; araçları da öyle.
  if (args.value(1) == "SteamLaunch") {
    static const QStringList tools{"AppId=404790", "AppId=365670", "AppId=1905180", "AppId=431730"};  // Godot, Blender, OBS, Aseprite
    return !tools.contains(args.value(2));
  }
  const auto name = [](const QString& path) { return path.section('/', -1); };
  // gamescope tek başına sayılmaz: geliştirme araçları da pencere açmak için kullanıyor.
  static const QStringList launchers{"gamemoderun", "umu-run", "lutris-wrapper"};
  if (launchers.contains(name(args[0])) || (args.size() > 1 && launchers.contains(name(args[1])))) return true;
  return name(args[0]).startsWith("java") && std::ranges::any_of(args, [](const QString& a) {
           return a.startsWith("net.minecraft.") || a == "org.prismlauncher.EntryPoint";
         });
}

bool ActivityWatcher::gameRunning() {
#ifdef _WIN32
  QUERY_USER_NOTIFICATION_STATE state{};
  return SUCCEEDED(::SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN;
#else
  for (const QFileInfo& process : QDir("/proc").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (!process.fileName()[0].isDigit() || process.ownerId() != ::getuid()) continue;
    QFile f(process.filePath() + "/cmdline");
    if (!f.open(QIODevice::ReadOnly)) continue;
    if (isGame(QString::fromUtf8(f.readAll()).split(QChar(0), Qt::SkipEmptyParts))) return true;
  }
  return false;
#endif
}

bool ActivityWatcher::usesMicrophone(const QByteArray& json) {
  for (const auto& v : QJsonDocument::fromJson(json).array()) {
    const QJsonObject stream = v.toObject(), p = stream["properties"].toObject();
    if (stream["corked"].toBool()) continue;                      // açık ama duraklatılmış
    if (p["stream.capture.sink"].toString() == "true") continue;  // hoparlörü kaydediyor (ekran kaydı)
    // Ses ayarları penceresindeki düzey göstergesi
    if (p["stream.monitor"].toString() == "true" || p["media.name"].toString() == "Peak detect" || stream["resample_method"].toString() == "peaks") continue;
    return true;
  }
  return false;
}
