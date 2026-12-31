#include "playlist.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>

#include "videojobs.h"

PlaylistReader::~PlaylistReader() { cancel(); }

bool PlaylistReader::isPlaylist(const QString& text) {
  const QUrl url(text);
  const QString host = url.host().toLower(), list = QUrlQuery(url).queryItemValue("list");
  if (host.endsWith("youtube.com") || host == "youtu.be")
    return !list.isEmpty() && !list.startsWith("RD") && list != "WL" && list != "LL";  // sonsuz karışık ve kişisel listeler hariç
  static const QRegularExpression path("^/(playlist|album|showcase|channel/[^/]+/videos)/|/sets/[^/]+");
  return VideoJobs::isKnownSite(text) && path.match(url.path()).hasMatch();
}

bool PlaylistReader::isOnlyPlaylist(const QString& text) {
  const QUrl url(text);
  return isPlaylist(text) && !QUrlQuery(url).hasQueryItem("v") && url.host().toLower() != "youtu.be";
}

void PlaylistReader::cancel() {
  if (!process_) return;
  process_->disconnect(this);
  process_->kill();
  process_->waitForFinished(1000);
  process_.reset();
  emit changed();
}

void PlaylistReader::read(const QString& url) {
  cancel();
  error_.clear();
  title_.clear();
  entries_.clear();
  truncated_ = false;
  const QString exe = VideoJobs::program();
  if (exe.isEmpty()) {
    error_ = "yt-dlp kurulu değil. Konsole'da şunu çalıştır: sudo pacman -S yt-dlp";
    emit changed();
    return;
  }
  QStringList args{"--ignore-config", "--encoding", "utf-8", "--flat-playlist", "--yes-playlist", "-J", "--socket-timeout", "20",
                   "--playlist-end", QString::number(kMaxEntries + 1)};
  if (!QStandardPaths::findExecutable("node").isEmpty()) args << "--js-runtimes" << "node";
  args << "--" << url;
  process_ = std::make_unique<QProcess>();
  const auto done = [this](bool ok) {
    if (!process_) return;
    QProcess* p = process_.release();
    p->deleteLater();
    if (ok) parse(p->readAllStandardOutput());
    else error_ = VideoJobs::errorText(QString::fromUtf8(p->readAllStandardError()));
    if (!ok || !error_.isEmpty()) entries_.clear();
    emit changed();
  };
  connect(process_.get(), &QProcess::finished, this, [done](int code, QProcess::ExitStatus s) { done(s == QProcess::NormalExit && code == 0); });
  connect(process_.get(), &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) {
    if (e == QProcess::FailedToStart) done(false);
  });
  process_->start(exe, args, QIODevice::ReadOnly);
  emit changed();
}

void PlaylistReader::parse(const QByteArray& json) {
  const QJsonObject list = QJsonDocument::fromJson(json).object();
  title_ = list["title"].toString().simplified().left(100);
  for (const auto& v : list["entries"].toArray()) {
    const QJsonObject e = v.toObject();
    const QUrl url(e["url"].toString());
    const QString title = e["title"].toString().simplified();
    if ((url.scheme() != "https" && url.scheme() != "http") || title == "[Private video]" || title == "[Deleted video]") continue;
    if (entries_.size() == kMaxEntries) {
      truncated_ = true;
      break;
    }
    entries_ << QVariantMap{{"url", url.toString(QUrl::FullyEncoded)}, {"title", title.isEmpty() ? url.toString() : title}, {"duration", e["duration"].toInt()}};
  }
  if (entries_.isEmpty()) error_ = "Bu listede indirilebilir video bulunamadı.";
}
