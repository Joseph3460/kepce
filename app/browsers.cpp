#include "browsers.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>

namespace {
constexpr const char* kName = "io.github.joseph3460.kepce";
constexpr const char* kFirefoxId = "kepce@joseph3460.github.io";
constexpr const char* kChromeOrigin = "chrome-extension://fjidaihkgaphigelmmeccafmeeafhgck/";  // manifest.chrome.json içindeki "key"
}  // namespace

#ifdef _WIN32
// Windows'ta tarayıcılar kayıt dosyasının yerini kayıt defterinden okur.
QStringList registerWithBrowsers(const QString& folder, const QString& hostPath) {
  struct Target {
    const char* key;
    bool firefox;
  };
  static const Target targets[] = {{"Mozilla", true}, {"Google\\Chrome", false}, {"Chromium", false}, {"Microsoft\\Edge", false},
                                   {"BraveSoftware\\Brave-Browser", false}, {"Vivaldi", false}};
  QStringList written;
  if (!QFile::exists(hostPath) || !QDir().mkpath(folder)) return written;
  for (const bool firefox : {true, false}) {
    QJsonObject manifest{{"name", kName}, {"description", "Kepçe indirme yöneticisi"}, {"path", QDir::toNativeSeparators(hostPath)}, {"type", "stdio"}};
    if (firefox) manifest["allowed_extensions"] = QJsonArray{kFirefoxId};
    else manifest["allowed_origins"] = QJsonArray{kChromeOrigin};
    const QString path = folder + (firefox ? "/firefox.json" : "/chrome.json");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(manifest).toJson()) < 0 || !file.commit()) continue;
    written << path;
    for (const Target& t : targets)
      if (t.firefox == firefox)
        QSettings(QString("HKEY_CURRENT_USER\\Software\\%1\\NativeMessagingHosts\\%2").arg(t.key, kName), QSettings::NativeFormat)
            .setValue(".", QDir::toNativeSeparators(path));
  }
  return written;
}
#else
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
#endif
