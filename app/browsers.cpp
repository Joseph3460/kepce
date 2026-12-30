#include "browsers.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace {
constexpr const char* kName = "io.github.joseph3460.kepce";
constexpr const char* kFirefoxId = "kepce@joseph3460.github.io";
constexpr const char* kChromeOrigin = "chrome-extension://fjidaihkgaphigelmmeccafmeeafhgck/";  // manifest.chrome.json içindeki "key"
}  // namespace

QStringList registerWithBrowsers(const QString& home, const QString& hostPath) {
  struct Target {
    const char *browser, *folder;
    bool firefox;
  };
  static const Target targets[] = {
      {".mozilla", "native-messaging-hosts", true},
      {".config/mozilla", "native-messaging-hosts", true},
      {".config/zen", "native-messaging-hosts", true},
      {".zen", "native-messaging-hosts", true},
      {".config/google-chrome", "NativeMessagingHosts", false},
      {".config/chromium", "NativeMessagingHosts", false},
      {".config/BraveSoftware/Brave-Browser", "NativeMessagingHosts", false},
      {".config/vivaldi", "NativeMessagingHosts", false},
      {".config/microsoft-edge", "NativeMessagingHosts", false},
  };
  QStringList written;
  if (!QFile::exists(hostPath)) return written;
  for (const Target& t : targets) {
    const QString base = home + "/" + t.browser;
    if (!QDir(base).exists()) continue;
    QJsonObject manifest{{"name", kName}, {"description", "Kepçe indirme yöneticisi"}, {"path", hostPath}, {"type", "stdio"}};
    if (t.firefox) manifest["allowed_extensions"] = QJsonArray{kFirefoxId};
    else manifest["allowed_origins"] = QJsonArray{kChromeOrigin};
    const QByteArray content = QJsonDocument(manifest).toJson();
    const QString path = base + "/" + t.folder + "/" + kName + ".json";
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == content) continue;
    QDir().mkpath(base + "/" + t.folder);
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit()) written << path;
  }
  return written;
}
