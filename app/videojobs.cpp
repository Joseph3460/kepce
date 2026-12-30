#include "videojobs.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <csignal>
#include <sys/prctl.h>
#include <unistd.h>

#include "filename.h"
#include "part_file.h"

using namespace kepce;

namespace {
constexpr const char* kPreparing = "Video hazırlanıyor…";
QString qs(const std::string& s) { return QString::fromStdString(s); }
}  // namespace

VideoJobs::VideoJobs(const QString& savePath, QObject* parent) : QObject(parent), savePath_(savePath) {
  QFile f(savePath_);
  if (!f.open(QIODevice::ReadOnly)) return;
  for (const auto& v : QJsonDocument::fromJson(f.readAll()).array()) {
    const QJsonObject o = v.toObject();
    const qint64 id = o["id"].toInteger();
    Job& job = jobs_[id];
    job.info.id = id;
    job.info.video = true;
    job.info.resumable = true;
    job.info.url = o["url"].toString().toStdString();
    job.info.name = o["name"].toString().toStdString();
    job.info.finalPath = o["path"].toString().toStdString();
    job.info.size = o["size"].toInteger(-1);
    job.info.downloaded = o["downloaded"].toInteger();
    job.info.note = o["note"].toString().toStdString();
    job.info.state = static_cast<State>(o["state"].toInt());
    if (job.info.state == State::Downloading) job.info.state = State::Queued;
    job.quality = o["quality"].toString();
    job.folder = o["folder"].toString();
  }
}

VideoJobs::~VideoJobs() {
  save();
  for (auto& [id, job] : jobs_) stop(job);
}

void VideoJobs::save() const {
  QJsonArray all;
  for (const auto& [id, job] : jobs_)
    all << QJsonObject{{"id", id},
                       {"url", qs(job.info.url)},
                       {"name", qs(job.info.name)},
                       {"path", qs(job.info.finalPath.string())},
                       {"size", static_cast<qint64>(job.info.size)},
                       {"downloaded", static_cast<qint64>(job.info.downloaded)},
                       {"note", job.info.state == State::Error ? qs(job.info.note) : QString()},
                       {"state", static_cast<int>(job.info.state)},
                       {"quality", job.quality},
                       {"folder", job.folder}};
  QSaveFile f(savePath_);
  if (!f.open(QIODevice::WriteOnly)) return;
  f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
  f.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
  f.commit();
}

std::vector<DownloadInfo> VideoJobs::list() const {
  std::vector<DownloadInfo> out;
  for (const auto& [id, job] : jobs_) out.push_back(job.info);
  return out;
}

int VideoJobs::running() const {
  return static_cast<int>(std::ranges::count_if(jobs_, [](const auto& p) { return p.second.process != nullptr; }));
}

qint64 VideoJobs::findUnfinished(const QString& url, const QString& quality) const {
  for (const auto& [id, job] : jobs_)
    if (job.info.state != State::Finished && qs(job.info.url) == url && job.quality == quality) return id;
  return 0;
}

QString VideoJobs::program() {
  const QString custom = qEnvironmentVariable("KEPCE_YTDLP");  // testler taklidini kullanır
  if (!custom.isEmpty()) return QFileInfo(custom).isExecutable() ? custom : QString();
  return QStandardPaths::findExecutable("yt-dlp");
}

QString VideoJobs::errorText(const QString& text) {
  const auto has = [&](const char* part) { return text.contains(part, Qt::CaseInsensitive); };
  if (has("DRM")) return "Bu yayın kopya korumalı, indirilemez.";
  if (has("Unsupported URL") || has("No video could be found") || has("no video formats"))
    return "Bu sayfada indirilebilir video bulunamadı.";
  if (has("Sign in") || has("log in") || has("login") || has("cookies") || has("members-only"))
    return "Bu video için siteye giriş gerekiyor; Kepçe bunu henüz indiremiyor.";
  if (has("Private video") || has("unavailable") || has("removed")) return "Video kaldırılmış veya gizli.";
  if (has("not available in your country") || has("geo")) return "Video bulunduğun ülkede izlenemiyor.";
  if (has("No space left")) return "Diskte yeterli yer yok.";
  if (has("timed out") || has("resolve") || has("Unable to download webpage") || has("Connection"))
    return "Bağlantı kurulamadı veya koptu.";
  if (has("ffmpeg")) return "Görüntü ve ses birleştirilemedi (ffmpeg gerekli).";
  return "Video indirilemedi. Site değişmiş olabilir; yt-dlp'yi güncellemeyi dene.";
}

QString VideoJobs::workDir(const Job& job) const {
  return job.folder + "/.kepce-video-" + QString::number(job.info.id);
}

void VideoJobs::clean(const Job& job) const { QDir(workDir(job)).removeRecursively(); }

void VideoJobs::setState(Job& job, State state) {
  job.info.state = state;
  if (state != State::Downloading) job.info.bytesPerSec = 0;
  save();
  emit updated(job.info);
}

void VideoJobs::add(qint64 id, const QString& url, const QString& title, const QString& quality, const QString& folder) {
  Job& job = jobs_[id];
  job.info.id = id;
  job.info.video = true;
  job.info.resumable = true;
  job.info.url = url.toStdString();
  job.info.name = (title.isEmpty() ? QUrl(url).host() : title).toStdString();
  job.info.mimeType = quality == "audio" ? "audio/mpeg" : "video/mp4";
  job.quality = quality;
  job.folder = folder;
  setState(job, State::Queued);
  start();
}

void VideoJobs::start() {
  bool changed = false;
  for (auto& [id, job] : jobs_) {
    if (running() >= kMaxRunning) break;
    if (job.info.state != State::Queued) continue;
    launch(job);
    changed = true;
  }
  if (changed) emit runningChanged();
}

void VideoJobs::launch(Job& job) {
  const QString exe = program();
  if (exe.isEmpty()) return fail(job, "yt-dlp kurulu değil. Konsole'da şunu çalıştır: sudo pacman -S yt-dlp");
  if (!QDir().mkpath(workDir(job))) return fail(job, "İndirme klasörü oluşturulamadı.");
  job.errors.clear();
  job.file.clear();
  job.finishedBytes = job.currentBytes = 0;

  QStringList args{"--ignore-config", "--no-playlist", "--newline", "--no-colors", "--continue", "--no-simulate",
                   "--progress", "-N", "4", "--socket-timeout", "20",
                   "--progress-template",
                   "download:KEPCE|%(progress.status)s|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|"
                   "%(progress.total_bytes_estimate)s|%(progress.speed)s",
                   "--print", "before_dl:KEPCE-BASLIK|%(filesize,filesize_approx)s|%(title)s",
                   "--print", "after_move:KEPCE-DOSYA|%(filepath)s"};
  // YouTube bir JavaScript çalıştırıcısı ister; yt-dlp Node'u ancak söylenirse kullanır.
  if (!QStandardPaths::findExecutable("node").isEmpty()) args << "--js-runtimes" << "node";
  if (job.quality == "audio") {
    args << "-f" << "ba/b" << "-x" << "--audio-format" << "mp3" << "--audio-quality" << "0";
  } else {
    const QString limit = job.quality == "best" ? QString() : "[height<=" + job.quality + "]";
    // Aynı çözünürlükte her oynatıcının açtığı mp4 yeğlenir.
    args << "-f" << "bv*" + limit + "+ba/b" + limit + "/b" << "-S" << "res,fps,ext:mp4:m4a"
         << "--merge-output-format" << "mp4/mkv";
  }
  if (rateLimit_ > 0) args << "--limit-rate" << QString::number(rateLimit_);
  args << "-o" << workDir(job).replace("%", "%%") + "/%(title).150B.%(ext)s" << "--" << qs(job.info.url);

  job.process = std::make_unique<QProcess>();
  QProcess* p = job.process.get();
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("PYTHONIOENCODING", "utf-8");
  p->setProcessEnvironment(env);
  // Ayrı süreç grubu: duraklatınca ffmpeg de durur. Kepçe çökerse yt-dlp arkada kalmaz.
  p->setChildProcessModifier([] {
    ::setsid();
    ::prctl(PR_SET_PDEATHSIG, SIGTERM);
  });
  const qint64 id = job.info.id;
  connect(p, &QProcess::readyReadStandardOutput, this, [this, id, p] {
    while (p->canReadLine()) readLine(jobs_.at(id), QString::fromUtf8(p->readLine()).trimmed());
  });
  connect(p, &QProcess::readyReadStandardError, this, [this, id, p] {
    Job& j = jobs_.at(id);
    j.errors = (j.errors + QString::fromUtf8(p->readAllStandardError())).right(8000);
  });
  connect(p, &QProcess::finished, this, [this, id](int code, QProcess::ExitStatus s) { onFinished(id, code, s); });
  connect(p, &QProcess::errorOccurred, this, [this, id](QProcess::ProcessError e) {
    if (e == QProcess::FailedToStart) onFinished(id, -1, QProcess::CrashExit);
  });
  job.info.note = kPreparing;
  job.info.activeConnections = 1;
  setState(job, State::Downloading);
  p->start(exe, args, QIODevice::ReadOnly);
}

void VideoJobs::readLine(Job& job, const QString& line) {
  DownloadInfo& i = job.info;
  if (line.startsWith("KEPCE-DOSYA|")) {
    job.file = line.section('|', 1);
    return;
  }
  if (line.startsWith("KEPCE-BASLIK|")) {
    if (const qint64 total = static_cast<qint64>(line.section('|', 1, 1).toDouble()); total > 0) i.size = total;
    if (const QString title = line.section('|', 2); !title.isEmpty()) i.name = title.toStdString();
    emit updated(i);
    return;
  }
  if (!line.startsWith("KEPCE|")) return;
  const QStringList f = line.split('|');
  if (f.size() < 6) return;
  // Görüntü ve ses ayrı ayrı iner; ilerleme ikisinin toplamıdır.
  const qint64 done = static_cast<qint64>(f[2].toDouble());
  qint64 total = static_cast<qint64>(f[3].toDouble());
  if (total <= 0) total = static_cast<qint64>(f[4].toDouble());
  job.currentBytes = done;
  i.downloaded = std::max<int64_t>(i.downloaded, job.finishedBytes + done);
  i.size = std::max<int64_t>({i.size, i.downloaded, job.finishedBytes + total});
  i.bytesPerSec = f[5].toDouble();
  i.note.clear();
  if (f[1] == "finished") {
    job.finishedBytes += done;
    job.currentBytes = 0;
    if (i.downloaded >= i.size) i.note = "Birleştiriliyor…";
  }
  if (job.lastUpdate.isValid() && job.lastUpdate.elapsed() < 250 && f[1] != "finished") return;
  job.lastUpdate.start();
  emit updated(i);
}

void VideoJobs::onFinished(qint64 id, int exitCode, QProcess::ExitStatus status) {
  Job& job = jobs_.at(id);
  if (!job.process) return;
  QProcess* p = job.process.release();
  while (p->isOpen() && p->canReadLine()) readLine(job, QString::fromUtf8(p->readLine()).trimmed());
  job.errors += QString::fromUtf8(p->readAllStandardError());
  p->deleteLater();
  job.info.activeConnections = 0;

  if (status != QProcess::NormalExit || exitCode != 0 || !QFileInfo::exists(job.file)) {
    // Uyarılar değil, yalnızca asıl hata satırı değerlendirilir.
    QString error;
    for (const QString& line : job.errors.split('\n'))
      if (line.startsWith("ERROR")) error += line + '\n';
    fail(job, errorText(error));
  } else {
    try {
      const std::filesystem::path from = job.file.toStdString();
      job.info.finalPath = moveInto(from, job.folder.toStdString(), sanitizeFilename(from.filename().string()));
      job.info.name = job.info.finalPath.filename().string();
      job.info.size = job.info.downloaded = static_cast<int64_t>(std::filesystem::file_size(job.info.finalPath));
      job.info.note.clear();
      clean(job);
      setState(job, State::Finished);
    } catch (const std::system_error&) {
      fail(job, "Video indi ama klasöre taşınamadı.");
    }
  }
  emit runningChanged();
  start();
}

void VideoJobs::fail(Job& job, const QString& reason) {
  job.info.note = reason.toStdString();
  job.info.error = ErrorCode::BadResponse;
  setState(job, State::Error);
}

void VideoJobs::stop(Job& job) {
  if (!job.process) return;
  QProcess* p = job.process.get();
  p->disconnect(this);
  if (p->processId() > 0) ::kill(static_cast<pid_t>(-p->processId()), SIGTERM);
  if (!p->waitForFinished(1000)) {
    if (p->processId() > 0) ::kill(static_cast<pid_t>(-p->processId()), SIGKILL);
    p->waitForFinished(1000);
  }
  job.process.reset();
  job.info.activeConnections = 0;
}

void VideoJobs::pause(qint64 id) {
  Job& job = jobs_.at(id);
  if (job.info.state != State::Downloading && job.info.state != State::Queued) return;
  stop(job);
  job.info.note.clear();
  setState(job, State::Paused);
  emit runningChanged();
  start();
}

void VideoJobs::resume(qint64 id) {
  Job& job = jobs_.at(id);
  if (job.info.state != State::Paused && job.info.state != State::Error) return;
  job.info.note.clear();
  job.info.error = ErrorCode::None;
  setState(job, State::Queued);
  start();
}

void VideoJobs::restart(qint64 id) {
  Job& job = jobs_.at(id);
  stop(job);
  clean(job);
  job.info.note.clear();
  job.info.error = ErrorCode::None;
  job.info.finalPath.clear();
  job.info.size = -1;
  job.info.downloaded = 0;
  setState(job, State::Queued);
  start();
}

void VideoJobs::remove(qint64 id) {
  Job& job = jobs_.at(id);
  stop(job);
  clean(job);
  jobs_.erase(id);
  save();
  emit runningChanged();
  start();
}

void VideoJobs::setRateLimit(qint64 bytesPerSecPerJob) {
  if (rateLimit_ == bytesPerSecPerJob) return;
  rateLimit_ = bytesPerSecPerJob;
  for (auto& [id, job] : jobs_) {
    if (!job.process) continue;
    stop(job);
    launch(job);
  }
}
