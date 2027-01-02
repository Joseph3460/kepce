#include "videojobs.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

#include "childprocess.h"
#include "filename.h"
#include "part_file.h"

using namespace kepce;

namespace {
constexpr const char* kPreparing = "Video hazırlanıyor…";
constexpr const char* kClipping = "Seçilen bölüm indiriliyor…";
constexpr const char* kSound = "Sesi indiriliyor…";
constexpr const char* kMerging = "Birleştiriliyor…";
constexpr const char* kMaybeOutdated = "Video indirilemedi. Site değişmiş olabilir; yt-dlp'yi güncellemeyi dene.";
constexpr const char* kOnlySound = "Yalnızca ses bulundu, görüntüsü indirilemedi. Videoyu biraz oynatıp yeniden dene.";
constexpr const char* kNoVideo = "Bu sayfada indirilebilir video bulunamadı.";
QString qs(const std::string& s) { return QString::fromStdString(s); }

// Dosya adında ":" kullanılamadığı için 12.30 biçimi.
QString clipSuffix(const VideoRequest& r) {
  const auto time = [](int s) {
    const QString minutes = QString("%1.%2").arg(s / 60 % 60, s >= 3600 ? 2 : 1, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    return s >= 3600 ? QString::number(s / 3600) + "." + minutes : minutes;
  };
  return " (" + time(r.clipStart) + "-" + (r.clipEnd > 0 ? time(r.clipEnd) : QString("son")) + ")";
}

// Yavaş bilgisayarda ffprobe geç açılabilir; erken vazgeçmek sessiz videoyu sesli saydırırdı.
constexpr int kProbeMs = 30000;

struct Streams {
  bool video = false, audio = false;
};
// Dosyanın içindekiler; okunamıyorsa ikisi de false.
Streams streamsOf(const QString& file) {
  QProcess probe;
  probe.start("ffprobe", {"-v", "error", "-show_entries", "stream=codec_type", "-of", "csv=p=0", file}, QIODevice::ReadOnly);
  if (!probe.waitForFinished(kProbeMs)) return {};
  const QByteArray streams = probe.readAllStandardOutput();
  return {streams.contains("video"), streams.contains("audio")};
}

// yt-dlp, videonun dışında kalan aralıkta boş dosya bırakıp "başarılı" der.
bool hasContent(const QString& file) {
  QProcess probe;
  probe.start("ffprobe", {"-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", file}, QIODevice::ReadOnly);
  return probe.waitForFinished(kProbeMs) && probe.readAllStandardOutput().trimmed().toDouble() > 0.1;
}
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
    job.request = {o["url"].toString(),   o["title"].toString(),   o["quality"].toString(), o["media"].toString(),
                   o["referer"].toString(), o["userAgent"].toString(), {},                     o["clipStart"].toInt(),
                   o["clipEnd"].toInt(), {}, o["number"].toInt(), o["audioTrack"].toString(), {}, o["subtitleLang"].toString(),
                   o["audioEmbedded"].toBool(), o["others"].toVariant().toStringList()};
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
                       {"quality", job.request.quality},
                       {"title", job.request.title},
                       {"media", job.request.media},
                       {"referer", job.request.referer},
                       {"userAgent", job.request.userAgent},
                       {"clipStart", job.request.clipStart},
                       {"clipEnd", job.request.clipEnd},
                       {"number", job.request.number},
                       {"audioTrack", job.request.audioTrack},
                       {"subtitleLang", job.request.subtitleLang},
                       {"audioEmbedded", job.request.audioEmbedded},
                       {"others", QJsonArray::fromStringList(job.request.others)},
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

qint64 VideoJobs::findUnfinished(const VideoRequest& r) const {
  // Aynı sayfada birden çok video olabilir; yakalanan yayın da aynıysa bu aynı videodur.
  const auto key = [](const VideoRequest& v) { return v.media.isEmpty() ? v.url : v.media; };
  for (const auto& [id, job] : jobs_) {
    const VideoRequest& other = job.request;
    if (job.info.state != State::Finished && key(other) == key(r) && other.quality == r.quality &&
        other.clipStart == r.clipStart && other.clipEnd == r.clipEnd && other.audioTrack == r.audioTrack && other.subtitleLang == r.subtitleLang)
      return id;
  }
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
    return kNoVideo;
  if (has("Sign in") || has("log in") || has("login") || has("cookies") || has("members-only"))
    return "Bu video için siteye giriş gerekiyor; Kepçe bunu henüz indiremiyor.";
  if (has("Private video") || has("unavailable") || has("removed")) return "Video kaldırılmış veya gizli.";
  if (has("not available in your country") || has("geo")) return "Video bulunduğun ülkede izlenemiyor.";
  if (has("No space left")) return "Diskte yeterli yer yok.";
  if (has("timed out") || has("resolve") || has("Unable to download webpage") || has("Connection"))
    return "Bağlantı kurulamadı veya koptu.";
  if (has("ffmpeg")) return "Görüntü ve ses birleştirilemedi (ffmpeg gerekli).";
  return kMaybeOutdated;
}

bool VideoJobs::mayBeOutdated(const QString& note) { return note == kMaybeOutdated || note == kNoVideo; }

void VideoJobs::setBlocked(bool blocked) {
  blocked_ = blocked;
  start();
}

QString VideoJobs::workDir(const Job& job) const {
  return job.folder + "/.kepce-video-" + QString::number(job.info.id);
}

void VideoJobs::clean(const Job& job) const { QDir(workDir(job)).removeRecursively(); }

QString VideoJobs::cookieFile(const Job& job) const {
  return QFileInfo(savePath_).path() + "/cerez-" + QString::number(job.info.id) + ".txt";
}

QString VideoJobs::subtitleFile(const Job& job) const {
  return QFileInfo(savePath_).path() + "/altyazi-" + QString::number(job.info.id) + ".vtt";
}

// yt-dlp'nin okuduğu Netscape biçimi. Dosya yalnızca kullanıcıya açıktır, iş bitince silinir.
void VideoJobs::writeCookies(const Job& job, const QJsonArray& cookies) const {
  if (cookies.isEmpty()) return;
  QByteArray text = "# Netscape HTTP Cookie File\n";
  for (const auto& v : cookies) {
    const QJsonObject c = v.toObject();
    const QString domain = c["domain"].toString();
    const QStringList fields{domain, domain.startsWith('.') ? "TRUE" : "FALSE", c["path"].toString("/"),
                             c["secure"].toBool() ? "TRUE" : "FALSE", QString::number(c["expires"].toInteger()),
                             c["name"].toString(), c["value"].toString()};
    const QString line = fields.join('\t');
    if (domain.isEmpty() || line.count('\t') != 6 || line.contains('\n') || line.contains('\r')) continue;
    text += line.toUtf8() + '\n';
  }
  QFile f(cookieFile(job));
  if (f.open(QIODevice::WriteOnly | QIODevice::Truncate, QFile::ReadOwner | QFile::WriteOwner)) f.write(text);
}

// Denenecek adresler. Tanınan sitede sayfa, ötekilerde tarayıcının gerçekten oynattığı yayın önce gelir.
QStringList VideoJobs::sources(const Job& job) {
  const VideoRequest& r = job.request;
  if (r.media.isEmpty()) return {r.url};
  if (isKnownSite(r.url)) return {r.url, r.media};
  return QStringList{r.media} + r.others + QStringList{r.url};
}

// Sessiz inen görüntünün sesi: önce aynı adres, sonra öteki yayın listeleri.
QStringList VideoJobs::soundSources(const Job& job) {
  const QString current = sources(job).value(static_cast<qsizetype>(job.source));
  QStringList all{current};
  for (const QString& url : sources(job))
    if (url != current && url != job.request.url) all << url;
  return all;
}

bool VideoJobs::isKnownSite(const QString& url) {
  const QString host = QUrl(url).host().toLower();
  for (const char* site : {"youtube.com", "youtu.be", "vimeo.com", "dailymotion.com", "twitch.tv", "tiktok.com",
                           "instagram.com", "twitter.com", "x.com", "facebook.com", "soundcloud.com", "izlesene.com"})
    if (host == site || host.endsWith(QString(".") + site)) return true;
  return false;
}

void VideoJobs::setState(Job& job, State state) {
  job.info.state = state;
  if (state != State::Downloading) job.info.bytesPerSec = 0;
  save();
  emit updated(job.info);
}

void VideoJobs::add(qint64 id, const VideoRequest& request, const QString& folder, bool hold) {
  Job& job = jobs_[id];
  job.info.id = id;
  job.info.video = true;
  job.info.resumable = true;
  job.info.url = request.url.toStdString();
  job.info.name = (request.title.isEmpty() ? QUrl(request.url).host() : request.title).toStdString();
  job.info.mimeType = request.quality == "audio" ? "audio/mpeg" : request.quality == "subs" ? "text/plain" : "video/mp4";
  job.request = request;
  job.request.cookies = {};
  job.request.subtitle.clear();
  if (!request.subtitle.isEmpty())
    if (QFile f(subtitleFile(job)); f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(request.subtitle.toUtf8());
  job.folder = folder;
  writeCookies(job, request.cookies);
  setState(job, hold ? State::Scheduled : State::Queued);
  start();
}

void VideoJobs::start() {
  if (blocked_) return;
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
  job.step = Job::Step::Video;
  job.video.clear();
  job.sound.clear();
  job.soundSource = 0;
  job.videoHasSound = false;
  job.soundLang.clear();
  job.sizeAnnounced = false;
  download(job);
}

void VideoJobs::download(Job& job) {
  const QString exe = program();
  if (exe.isEmpty()) return fail(job, "yt-dlp kurulu değil. Konsole'da şunu çalıştır: sudo pacman -S yt-dlp");
  if (!QDir().mkpath(workDir(job))) return fail(job, "İndirme klasörü oluşturulamadı.");
  job.errors.clear();
  job.file.clear();
  job.part.clear();
  job.partSize = -1;
  job.info.watchable = false;
  job.finishedBytes = job.video.isEmpty() ? 0 : QFileInfo(job.video).size();
  job.currentBytes = 0;

  // Kodlama verilmezse Windows'ta çıktıdaki Türkçe harfler, dolayısıyla dosya yolu bozulur.
  QStringList args{"--ignore-config", "--encoding", "utf-8", "--no-playlist", "--newline", "--no-colors", "--continue", "--no-simulate",
                   "--progress", "-N", "4", "--socket-timeout", "20",
                   "--progress-template",
                   "download:KEPCE|%(progress.status)s|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|"
                   "%(progress.total_bytes_estimate)s|%(progress.speed)s|%(info.vcodec)s|%(info.acodec)s|%(progress.tmpfilename)s",
                   "--print", "before_dl:KEPCE-BASLIK|%(filesize,filesize_approx)s|%(title)s",
                   "--print", "after_move:KEPCE-DIL|%(language)s", "--print", "after_move:KEPCE-DOSYA|%(filepath)s"};
  // YouTube bir JavaScript çalıştırıcısı ister; yt-dlp Node'u ancak söylenirse kullanır.
  if (!QStandardPaths::findExecutable("node").isEmpty()) args << "--js-runtimes" << "node";
  const bool soundStep = job.step == Job::Step::Sound;
  const QString url = soundStep ? soundSources(job).value(job.soundSource) : sources(job).value(static_cast<qsizetype>(job.source));
  const VideoRequest& r = job.request;
  const bool stream = url != r.url;  // sayfa değil, yakalanan yayın
  // Oynatıcıda seçili ses; adı yalnızca yakalanan yayın listesinde geçerlidir.
  QString chosen;
  if (url == r.media && !r.audioTrack.isEmpty() && !r.audioEmbedded) {
    const QString name = QString(r.audioTrack).replace("\\", "\\\\").replace("\"", "\\\"");
    chosen = "ba[format_note=\"" + name + "\"]/ba[language=\"" + name + "\"]";  // HLS adla, DASH dille tanınır
  }
  const QString sound = chosen.isEmpty() ? "ba" : chosen + "/ba";
  if (job.request.quality == "subs") {
    args << "--skip-download" << "--write-subs" << "--write-auto-subs" << "--sub-langs" << "tr(-TR)?,en(-US|-GB|-orig)?"
         << "--convert-subs" << "srt";
  } else if (soundStep) {
    // Tek başına duran listenin içeriği bilinmez ("b"); görüntünün kendi sesi varsa yalnızca seçilen ses onun yerini alır.
    args << "-f" << (job.soundSource > 0 ? QString("ba/b") : job.videoHasSound ? chosen : sound);
  } else if (job.request.quality == "audio") {
    args << "-f" << (stream && r.audioEmbedded ? QString("b[acodec!=none]/") : QString()) + sound + "/b" << "-x" << "--audio-format" << "mp3" << "--audio-quality" << "0";
  } else {
    const QString limit = job.request.quality == "best" ? QString() : "[height<=" + job.request.quality + "]";
    // Aynı çözünürlükte her oynatıcının açtığı mp4 yeğlenir.
    args << "-f" << (chosen.isEmpty() ? "bv*" + limit + "+ba/b" + limit + "/b" : "bv*" + limit + "/b" + limit + "/b") << "-S" << "res,fps,ext:mp4:m4a"
         << "--merge-output-format" << "mp4/mkv";
  }
  if (job.request.isClip()) {
    const QString end = job.request.clipEnd > 0 ? QString::number(job.request.clipEnd) : QString("inf");
    // Hassas kesim: yeniden kodlar, ama tam istenen karede başlar.
    args << "--download-sections" << "*" + QString::number(job.request.clipStart) + "-" + end << "--force-keyframes-at-cuts";
  }
  if (rateLimit_ > 0) args << "--limit-rate" << QString::number(rateLimit_);
  if (QFile::exists(cookieFile(job))) args << "--cookies" << cookieFile(job);
  if (!r.userAgent.isEmpty() && !isKnownSite(r.url)) args << "--user-agent" << r.userAgent;
  QString name = "%(title).150B";
  if (stream) {
    // Yayın listesinin adı "index" gibi anlamsızdır; sayfanın başlığı kullanılır.
    name = qs(sanitizeFilename(r.title.left(70).replace('/', ' ').toStdString())).replace("%", "%%");
    if (!r.referer.isEmpty()) {
      const QUrl from(r.referer);
      args << "--add-headers" << "Referer:" + r.referer << "--add-headers" << "Origin:" + from.scheme() + "://" + from.authority();
    }
  }
  if (r.isClip()) name += clipSuffix(r);
  if (r.number > 0) name = QString("%1 - ").arg(r.number, 2, 10, QChar('0')) + name;
  if (job.step == Job::Step::Sound) name = "ses";
  args << "-o" << workDir(job).replace("%", "%%") + "/" + name + ".%(ext)s" << "--" << url;
  job.info.note = job.step == Job::Step::Sound ? kSound : r.isClip() ? kClipping : kPreparing;
  run(job, exe, args);
}

void VideoJobs::fetchSound(Job& job, bool videoHasSound) {
  job.videoHasSound = videoHasSound;
  job.step = Job::Step::Sound;
  job.video = job.file;
  download(job);
}

void VideoJobs::merge(Job& job, QString sound) {
  job.step = Job::Step::Merge;
  // mp4 her ses türünü almaz; öteki kapsayıcılar için mkv güvenlidir.
  const bool mp4 = job.video.endsWith(".mp4");
  job.file = workDir(job) + "/birlesik." + (mp4 ? "mp4" : "mkv");
  const QString subtitle = subtitleFile(job);
  const bool hasSubtitle = QFile::exists(subtitle);
  QStringList args{"-y", "-loglevel", "error", "-i", job.video};
  if (!sound.isEmpty()) args << "-i" << sound;
  if (hasSubtitle) args << "-f" << "webvtt" << "-i" << subtitle;
  args << "-map" << "0:v" << "-map" << (sound.isEmpty() ? "0:a?" : "1:a");
  if (hasSubtitle) {
    static const QMap<QString, QString> codes{{"tr", "tur"}, {"en", "eng"}, {"de", "ger"}, {"fr", "fre"}, {"es", "spa"},
                                              {"it", "ita"}, {"ru", "rus"}, {"ar", "ara"}, {"ja", "jpn"}, {"ko", "kor"}};
    // Oynatıcılar "varsayılan" işaretli altyazıyı kendiliğinden gösterir.
    args << "-map" << (sound.isEmpty() ? "1:s" : "2:s") << "-c:s" << (mp4 ? "mov_text" : "srt") << "-disposition:s:0" << "default"
         << "-metadata:s:s:0" << "language=" + codes.value(job.request.subtitleLang, "und");
  }
  static const QRegularExpression language("^[a-z]{3}$");
  if (!sound.isEmpty() && language.match(job.soundLang).hasMatch()) args << "-metadata:s:a:0" << "language=" + job.soundLang;
  args << "-c:v" << "copy" << "-c:a" << "copy" << job.file;
  job.info.note = kMerging;
  run(job, "ffmpeg", args);
}

void VideoJobs::run(Job& job, const QString& program, const QStringList& args) {
  job.process = std::make_unique<QProcess>();
  QProcess* p = job.process.get();
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("PYTHONIOENCODING", "utf-8");
  p->setProcessEnvironment(env);
  childprocess::prepare(*p);
  connect(p, &QProcess::started, this, [p] { childprocess::started(*p); });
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
  job.info.activeConnections = 1;
  setState(job, State::Downloading);
  p->start(program, args, QIODevice::ReadOnly);
}

void VideoJobs::readLine(Job& job, const QString& line) {
  DownloadInfo& i = job.info;
  if (line.startsWith("KEPCE-DIL|")) {
    job.soundLang = line.section('|', 1);
    return;
  }
  if (line.startsWith("KEPCE-DOSYA|")) {
    job.file = line.section('|', 1);
    return;
  }
  if (line.startsWith("KEPCE-BASLIK|")) {
    if (job.step == Job::Step::Sound) return;
    if (const qint64 total = static_cast<qint64>(line.section('|', 1, 1).toDouble()); total > 0 && !job.request.isClip()) {
      i.size = total;
      job.sizeAnnounced = true;
    }
    const bool page = sources(job).value(static_cast<qsizetype>(job.source)) == job.request.url;
    if (const QString title = line.section('|', 2); !title.isEmpty() && page) i.name = title.toStdString();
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
  // Parça parça yayında toplam yalnızca tahmindir ve başta çok şaşabilir; en son tahmin geçerlidir.
  const bool guess = f[3].toDouble() <= 0;
  const int64_t known = guess && !job.sizeAnnounced ? 0 : i.size;
  i.size = std::max<int64_t>({known, i.downloaded, guess && job.sizeAnnounced ? 0 : job.finishedBytes + total});
  i.bytesPerSec = f[5].toDouble();
  i.note.clear();
  // Görüntü ve ses ayrı iniyorsa biri "none" olur; o zaman birleşmeden izlenemez.
  if (job.step == Job::Step::Video && f.size() > 8 && f[6] != "none" && f[7] != "none" && job.request.quality != "audio") {
    job.part = line.section('|', 8);
    job.partSize = f[3].toDouble() > 0 ? static_cast<qint64>(f[3].toDouble()) : -1;
    i.watchable = f[1] == "downloading" && done > 0;
  }
  if (f[1] == "finished") {
    job.finishedBytes += done;
    job.currentBytes = 0;
    if (i.downloaded >= i.size) i.note = kMerging;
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

  const bool ok = status == QProcess::NormalExit && exitCode == 0 && QFileInfo::exists(job.file);
  if (job.step == Job::Step::Sound) {
    if (ok && streamsOf(job.file).audio) return merge(job, job.file);  // kopyası gider; merge job.file değerini değiştirir
    const bool missing = ok || job.soundSource > 0 || job.errors.contains("Requested format is not available");
    if (missing && !job.videoHasSound && job.soundSource + 1 < soundSources(job).size()) {
      ++job.soundSource;
      return download(job);
    }
    if (!missing) {
      fail(job, "Görüntü indi ama sesi indirilemedi. Yeniden dene; görüntü baştan inmez.");
      emit runningChanged();
      return start();
    }
    if (QFile::exists(subtitleFile(job))) return merge(job, {});
    job.file = job.video;  // yayının gerçekten sesi yok
    exitCode = 0;
    status = QProcess::NormalExit;
  } else if (job.step == Job::Step::Merge) {
    if (!ok) {
      fail(job, "Görüntü ve ses birleştirilemedi.");
      emit runningChanged();
      return start();
    }
    const QFileInfo video(job.video);
    const QString named = video.path() + "/" + video.completeBaseName() + "." + QFileInfo(job.file).suffix();
    QFile::remove(job.video);
    if (QFile::rename(job.file, named)) job.file = named;
  } else if (ok && job.request.quality != "audio" && job.request.quality != "subs") {
    const Streams in = streamsOf(job.file);
    const bool stream = sources(job).value(static_cast<qsizetype>(job.source)) != job.request.url;
    if (in.video && !in.audio) {
      if (job.sound.isEmpty()) return fetchSound(job, false);
      job.video = job.file;
      return merge(job, job.sound);
    }
    if (stream && in.audio && !in.video) {  // yakalanan, sesin listesiymiş; görüntü öteki listelerde olabilir
      if (job.firstError.isEmpty()) job.firstError = kOnlySound;
      if (static_cast<qsizetype>(job.source) < job.request.others.size()) {
        const QString kept = workDir(job) + "/ayri-ses." + QFileInfo(job.file).suffix();
        if (job.sound.isEmpty() && QFile::rename(job.file, kept)) job.sound = kept;
        else QFile::remove(job.file);
        ++job.source;
        return download(job);
      }
      job.errors = "ERROR: " + QString(kOnlySound);
      job.file.clear();
    } else if (stream && in.video && !job.request.audioTrack.isEmpty() && !job.request.audioEmbedded &&
               sources(job).value(static_cast<qsizetype>(job.source)) == job.request.media) {
      return fetchSound(job, true);  // yt-dlp görüntünün içindeki sesi (ör. dublaj) seçilenle değiştirmez
    }
    if (QFile::exists(subtitleFile(job)) && hasContent(job.file)) {
      job.video = job.file;
      return merge(job, {});
    }
  }

  const bool subs = job.request.quality == "subs";
  if (subs && takeSubtitles(job)) {
    // Bir dil inmese bile öteki yeter.
  } else if (subs && status == QProcess::NormalExit && exitCode == 0) {
    clean(job);
    fail(job, "Bu videoda Türkçe veya İngilizce altyazı yok.");
  } else if (status != QProcess::NormalExit || exitCode != 0 || !QFileInfo::exists(job.file)) {
    // Uyarılar değil, yalnızca asıl hata satırı değerlendirilir.
    QString error;
    for (const QString& line : job.errors.split('\n'))
      if (line.startsWith("ERROR")) error += line + '\n';
    if (static_cast<qsizetype>(job.source) + 1 < sources(job).size() && !error.contains("DRM")) {
      if (job.firstError.isEmpty()) job.firstError = errorText(error);
      ++job.source;  // bu adres olmadı, sıradakini dene
      clean(job);
      job.info.size = -1;
      job.info.downloaded = 0;
      return launch(job);
    }
    if (job.request.isClip() && error.contains("ffmpeg exited"))
      return fail(job, "Bu site bölüm indirmeye izin vermiyor. Videonun tamamını indirmeyi dene."), emit runningChanged(), start();
    if (job.source > 0 && job.firstError != kNoVideo) error.clear();
    fail(job, error.isEmpty() && job.source > 0 ? job.firstError : errorText(error));
  } else if (job.request.isClip() && !hasContent(job.file)) {
    clean(job);
    fail(job, "Seçtiğin bölüm videonun dışında kalıyor.");
  } else {
    try {
      const std::filesystem::path from = job.file.toStdString();
      job.info.finalPath = moveInto(from, job.folder.toStdString(), sanitizeFilename(from.filename().string()));
      job.info.name = job.info.finalPath.filename().string();
      job.info.size = job.info.downloaded = static_cast<int64_t>(std::filesystem::file_size(job.info.finalPath));
      job.info.note.clear();
      clean(job);
      QFile::remove(cookieFile(job));
      setState(job, State::Finished);
    } catch (const std::system_error&) {
      fail(job, "Video indi ama klasöre taşınamadı.");
    }
  }
  emit runningChanged();
  start();
}

bool VideoJobs::takeSubtitles(Job& job) {
  QStringList files = QDir(workDir(job)).entryList({"*.srt"}, QDir::Files, QDir::Name);
  if (files.isEmpty()) return false;
  std::ranges::stable_partition(files, [](const QString& f) { return f.contains(".tr"); });  // listede Türkçesi görünsün
  try {
    int64_t total = 0;
    job.info.finalPath.clear();
    for (const QString& f : files) {
      const std::filesystem::path from = (workDir(job) + "/" + f).toStdString();
      const auto to = moveInto(from, job.folder.toStdString(), sanitizeFilename(f.toStdString()));
      total += static_cast<int64_t>(std::filesystem::file_size(to));
      if (job.info.finalPath.empty()) job.info.finalPath = to;
    }
    job.info.name = job.info.finalPath.filename().string();
    job.info.size = job.info.downloaded = total;
  } catch (const std::system_error&) {
    return false;
  }
  job.info.note.clear();
  clean(job);
  QFile::remove(cookieFile(job));
  setState(job, State::Finished);
  return true;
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
  childprocess::stop(*p);
  job.process.reset();
  job.info.activeConnections = 0;
}

void VideoJobs::pause(qint64 id, State target) {
  Job& job = jobs_.at(id);
  if (job.info.state == State::Finished || job.info.state == target) return;
  if (job.info.state == State::Error && target == State::Paused) return;
  stop(job);
  job.info.note.clear();
  setState(job, target);
  emit runningChanged();
  start();
}

void VideoJobs::resume(qint64 id) {
  Job& job = jobs_.at(id);
  if (job.info.state != State::Paused && job.info.state != State::Error && job.info.state != State::Scheduled) return;
  if (job.info.state == State::Error) job.source = 0, job.firstError.clear();
  job.info.note.clear();
  job.info.error = ErrorCode::None;
  setState(job, State::Queued);
  start();
}

void VideoJobs::restart(qint64 id) {
  Job& job = jobs_.at(id);
  stop(job);
  clean(job);
  job.source = 0;
  job.firstError.clear();
  job.info.note.clear();
  job.info.error = ErrorCode::None;
  job.info.finalPath.clear();
  job.info.size = -1;
  job.info.downloaded = 0;
  setState(job, State::Queued);
  start();
}

void VideoJobs::setFinalPath(qint64 id, const std::filesystem::path& path) {
  Job& job = jobs_.at(id);
  job.info.finalPath = path;
  job.info.name = path.filename().string();
  setState(job, job.info.state);
}

void VideoJobs::remove(qint64 id) {
  Job& job = jobs_.at(id);
  stop(job);
  clean(job);
  QFile::remove(cookieFile(job));
  QFile::remove(subtitleFile(job));
  jobs_.erase(id);
  save();
  emit runningChanged();
  start();
}

void VideoJobs::setRateLimit(qint64 bytesPerSecPerJob) {
  if (rateLimit_ == bytesPerSecPerJob) return;
  rateLimit_ = bytesPerSecPerJob;
  for (auto& [id, job] : jobs_) {
    // Bölümü ffmpeg indirir ve sınırı uygulamaz; yeniden başlatmak yalnızca ineni boşa götürür.
    if (!job.process || job.request.isClip()) continue;
    stop(job);
    launch(job);
  }
}
