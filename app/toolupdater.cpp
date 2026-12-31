#include "toolupdater.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTimer>

namespace {
constexpr const char* kReleases = "https://api.github.com/repos/yt-dlp/yt-dlp/releases/latest";
}

QString ToolUpdater::target() {
  const QString custom = qEnvironmentVariable("KEPCE_YTDLP");
  return custom.isEmpty() ? QCoreApplication::applicationDirPath() + "/yt-dlp.exe" : custom;
}

bool ToolUpdater::supported() {
  if (qEnvironmentVariableIsSet("KEPCE_YTDLP_RELEASES")) return true;  // testler
#ifdef _WIN32
  return !qEnvironmentVariableIsSet("KEPCE_YTDLP") && QFileInfo(target()).isWritable();  // başkasının yt-dlp'sine dokunma
#else
  return false;
#endif
}

ToolUpdater::ToolUpdater(QObject* parent) : QObject(parent) {
  if (supported() && QFile::exists(backup()) && (!QFile::exists(target()) || QFile::remove(target()))) QFile::rename(backup(), target());
}

ToolUpdater::~ToolUpdater() {
  if (!process_) return;
  process_->disconnect(this);
  process_->kill();
  process_->waitForFinished(2000);
}

QString ToolUpdater::label() const {
  return available_.isEmpty() ? QString() : size_ > 0 ? QString("Güncelle (%1 MB)").arg((size_ + 500000) / 1000000) : QString("Güncelle");
}

void ToolUpdater::run(const QStringList& args, int timeoutMs, Done done) {
  process_ = std::make_unique<QProcess>();
  QProcess* p = process_.get();
  const auto end = [this, p, done](bool ok) {
    if (process_.get() != p) return;
    process_.release()->deleteLater();
    done(ok, QString::fromUtf8(p->readAllStandardOutput()).trimmed());
  };
  connect(p, &QProcess::finished, this, [end](int code, QProcess::ExitStatus s) { end(s == QProcess::NormalExit && code == 0); });
  connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) {
    if (e == QProcess::FailedToStart) end(false);
  });
  QTimer::singleShot(timeoutMs, p, [p] { p->kill(); });
  p->start(target(), args, QIODevice::ReadOnly);
}

void ToolUpdater::check(bool force) {
  const QDateTime now = QDateTime::currentDateTimeUtc();
  if (!supported() || checking_ || busy_ || (!force && checkedAt_.isValid() && checkedAt_.secsTo(now) < 3600)) return;
  checking_ = true;
  QNetworkRequest request(QUrl(qEnvironmentVariable("KEPCE_YTDLP_RELEASES", kReleases)));
  request.setTransferTimeout(20000);
  QNetworkReply* reply = network_.get(request);
  connect(reply, &QNetworkReply::finished, this, [this, reply, now] {
    reply->deleteLater();
    const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
    const QString latest = release["tag_name"].toString();
    if (reply->error() != QNetworkReply::NoError || latest.isEmpty()) {
      checking_ = false;  // internet yok; sonraki hatada yeniden sorulur
      return;
    }
    checkedAt_ = now;
    qint64 size = 0;
    for (const auto& a : release["assets"].toArray())
      if (a.toObject()["name"].toString() == "yt-dlp.exe") size = a.toObject()["size"].toInteger();
    run({"--version"}, 30000, [this, latest, size](bool ok, const QString& installed) {
      checking_ = false;
      // Sürüm adları tarihtir (2026.12.12), metin sırası yeter. Hiç açılmayan dosya da eskimiş sayılır.
      const QString found = !ok || latest > installed ? latest : QString();
      if (found == available_) return;
      available_ = found;
      size_ = size;
      emit changed();
    });
  });
}

void ToolUpdater::update() {
  if (busy_ || checking_ || available_.isEmpty()) return;
  busy_ = true;
  emit changed();
  QFile::remove(backup());
  if (!QFile::copy(target(), backup())) return finish(false);
  run({"--ignore-config", "-U"}, 600000, [this](bool ok, const QString&) {
    if (!ok) return finish(false);
    run({"--version"}, 60000, [this](bool works, const QString& version) { finish(works && version >= available_); });
  });
}

void ToolUpdater::finish(bool ok) {
  if (ok) {
    available_.clear();
    QFile::remove(backup());
  } else if (QFile::exists(backup()) && (!QFile::exists(target()) || QFile::remove(target()))) {
    QFile::rename(backup(), target());
  }
  busy_ = false;
  emit changed();
  emit finished(ok);
}
