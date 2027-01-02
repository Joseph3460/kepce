#include "backend.h"

#include <cerrno>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include "filename.h"
#include "text.h"
#include "sysfile.h"

using namespace kepce;

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

// Yapıştırılan metin tek bir http(s) linkiyse onu, değilse boş metin döner.
QString cleanUrl(const QString& text) {
  const QString t = text.trimmed();
  if (t.contains(QRegularExpression("\\s"))) return {};
  const QUrl url(t);
  const QString scheme = url.scheme().toLower();
  return url.isValid() && !url.host().isEmpty() && (scheme == "http" || scheme == "https") ? t : QString();
}

constexpr const char* kTime = "HH:mm";
constexpr const char* kBadTime = "Geçerli bir saat seç.";
constexpr const char* kFileGone = "Dosya yerinde yok; taşınmış veya silinmiş olabilir.";
constexpr const char* kBadLink = "Geçerli bir link yapıştır (http:// veya https:// ile başlamalı).";

}  // namespace

Backend::Backend(const QString& dbPath, const QString& settingsPath, QObject* parent, Clock clock)
    : QObject(parent), settings_(settingsPath, QSettings::IniFormat),
      clock_(clock ? std::move(clock) : [] { return QDateTime::currentDateTime(); }),
      timesPath_(QFileInfo(dbPath).path() + "/zamanlar.json") {
  model_.setScheduleText([this](qint64 id) { return scheduleText(id); });
  filter_.setSourceModel(&model_);
  loadFolderSettings();
  summaryTimer_.setSingleShot(true);
  summaryTimer_.setInterval(100);
  connect(&summaryTimer_, &QTimer::timeout, this, &Backend::summaryChanged);

  shutdownTimer_.setInterval(1000);
  connect(&shutdownTimer_, &QTimer::timeout, this, &Backend::shutdownTick);
  powerOff_ = [] {
    if (qEnvironmentVariableIsSet("KEPCE_TEST")) return;  // testler bilgisayarı asla kapatmasın
#ifdef _WIN32
    QProcess::startDetached("shutdown", {"/s", "/t", "0"});  // /f yok: kaydedilmemiş iş varsa Windows sorar
    return;
#endif
    // KDE açık uygulamalara kaydetme fırsatı verir.
    auto call = QDBusMessage::createMethodCall("org.kde.Shutdown", "/Shutdown", "org.kde.Shutdown", "logoutAndShutdown");
    if (needsDirectPowerOff(QDBusConnection::sessionBus().call(call, QDBus::Block, 10000)))
      QProcess::startDetached("systemctl", {"poweroff"});
  };

  EngineOptions options;
  options.dbPath = dbPath.toStdString();
  options.chooseDir = [this](const std::string& name, const std::string& mime, const DownloadRequest& r) {
    return folderFor(name, mime, {r.url, r.referer});
  };
  options.onUpdate = [this](const DownloadInfo& info) {
    QMetaObject::invokeMethod(this, [this, info] { apply(info); }, Qt::QueuedConnection);
  };
  engine_ = std::make_unique<Engine>(std::move(options));
  for (const DownloadInfo& info : engine_->list()) model_.apply(info);
  engine_->setMaxActive(maxActive());
  videos_ = std::make_unique<VideoJobs>(QFileInfo(dbPath).path() + "/videolar.json");
  for (const DownloadInfo& info : videos_->list()) model_.apply(info);
  connect(videos_.get(), &VideoJobs::updated, this, &Backend::apply);
  connect(videos_.get(), &VideoJobs::runningChanged, this, &Backend::shareRateLimit);
  shareRateLimit();
  history_ = std::make_unique<History>(QFileInfo(dbPath).path() + "/gecmis.jsonl");
  if (history_->isNew())  // özellikten önce bitenler: tarih olarak dosyanınki
    for (auto it = model_.all().rbegin(); it != model_.all().rend(); ++it)
      if (it->state == State::Finished && QFileInfo::exists(qs(it->finalPath.string()))) recordFinished(*it, true);
  QFile times(timesPath_);
  if (times.open(QIODevice::ReadOnly)) {
    const QJsonObject saved = QJsonDocument::fromJson(times.readAll()).object();
    for (auto it = saved.begin(); it != saved.end(); ++it)
      if (model_.find(it.key().toLongLong())) times_[it.key().toLongLong()] = QDateTime::fromString(it.value().toString(), Qt::ISODate);
  }
  checkSchedule();  // hiçbir şey başlamadan: saat dışındaysak kimse bağlanmasın
  engine_->resumeInterrupted();
  videos_->start();
  connect(&scheduleTimer_, &QTimer::timeout, this, &Backend::checkSchedule);
  if (!qEnvironmentVariableIsSet("KEPCE_TEST")) {  // testler bilgisayarın o anki durumundan etkilenmesin
    watcher_ = std::make_unique<ActivityWatcher>();
    connect(watcher_.get(), &ActivityWatcher::checked, this, &Backend::setActivity);
  }
  model_.setUpdate(updaterSupported(), {});
  connect(&updater_, &ToolUpdater::changed, this, [this] {
    videos_->setBlocked(updater_.busy());
    model_.setUpdate(updaterSupported(), updateLabel());
    emit updateChanged();
    updateIfIdle();
  });
  connect(videos_.get(), &VideoJobs::runningChanged, this, &Backend::updateIfIdle);
  connect(&updater_, &ToolUpdater::finished, this, [this](bool ok) {
    const qint64 id = std::exchange(retryAfterUpdate_, 0);
    if (ok && id && model_.find(id)) resume(id);
    if (id) emit updateFinished(ok ? "Video indirici güncellendi, video yeniden deneniyor." : "Güncellenemedi, eski sürüm duruyor. İnternetini denetleyip yeniden dene.");
  });
  if (updaterSupported()) {
    connect(&updateTimer_, &QTimer::timeout, this, [this] {
      updateTimer_.start(24 * 3600 * 1000);
      if (autoUpdate()) updater_.check(true);
    });
    updateTimer_.start(60 * 1000);  // açılışı yavaşlatmasın
  }
  connect(this, &Backend::summaryChanged, this, &Backend::watchIfNeeded);
  watchIfNeeded();
  scheduleTimer_.start(15000);  // kısa aralık: uykudan uyanınca kaçan zaman hemen yakalansın
}

Backend::~Backend() {
  videos_.reset();
  engine_.reset();
}

void Backend::apply(const DownloadInfo& info) {
  if (removed_.contains(info.id)) return;
  if (pending_.contains(info.id)) return applyPending(info);
  const State before = model_.apply(info);
  if (before != info.state) {
    if (info.state == State::Finished) {
      recordFinished(info);
      emit downloadFinished(info.id, qs(info.name));
    }
    if (info.state == State::Error && info.video && VideoJobs::mayBeOutdated(qs(info.note))) updater_.check();
    if (info.state == State::Error)
      emit downloadFailed(info.id, qs(info.name), qs(info.note.empty() ? errorText(info.error, info.httpStatus) : info.note));
  }
  // Kullanıcının duraklatması değil, son indirmenin bitmesi kapatmayı başlatır.
  if (before != info.state && (info.state == State::Finished || info.state == State::Error) && shutdownWhenDone_ && shutdownIn_ == 0 && !workLeft()) {
    shutdownIn_ = kShutdownDelay;
    shutdownTimer_.start();
    emit shutdownChanged();
  }
  if (!summaryTimer_.isActive()) summaryTimer_.start();
}

bool Backend::workLeft() const {
  return !pending_.empty() || std::ranges::any_of(model_.all(), [](const DownloadInfo& i) {
    return i.state == State::Downloading || i.state == State::Queued || i.state == State::Scheduled;
  });
}

void Backend::setShutdownWhenDone(bool on) {
  if (on && !workLeft()) on = false;  // beklenecek bir şey yok
  shutdownWhenDone_ = on;
  shutdownIn_ = 0;
  shutdownTimer_.stop();
  emit shutdownChanged();
}

bool Backend::needsDirectPowerOff(const QDBusMessage& reply) {
  const auto error = QDBusError(reply).type();
  return error == QDBusError::ServiceUnknown || error == QDBusError::Disconnected;
}

void Backend::shutdownTick() {
  if (shutdownIn_ == 0) return;
  if (workLeft()) {  // geri sayarken yeni indirme eklendi; o da bitince yeniden sayılır
    shutdownIn_ = 0;
    shutdownTimer_.stop();
    emit shutdownChanged();
    return;
  }
  if (phone_.status() == "sending") return;  // telefona giden dosya yarım kalmasın
  if (--shutdownIn_ > 0) return emit shutdownChanged();
  setShutdownWhenDone(false);
  powerOff_();
}

QString Backend::checkFile(qint64 id) {
  const DownloadInfo* info = model_.find(id);
  if (!info || info->state != State::Finished) return "Önce indirmenin bitmesi gerekiyor.";
  return checker_.start(qs(info->finalPath.string()));
}

QVariantMap Backend::counts() const {
  QVariantMap out;
  for (const char* group : {"all", "active", "waiting", "done"})
    out[group] = static_cast<int>(std::ranges::count_if(
        model_.all(), [&](const DownloadInfo& i) { return FilterModel::inGroup(i.state, group); }));
  return out;
}

QVariantList Backend::categories() const {
  static const char* icons[] = {"folder-videos-symbolic",    "folder-music-symbolic",       "folder-tar-symbolic",
                                "folder-documents-symbolic", "application-x-executable-symbolic", "folder-symbolic"};
  QVariantList out;
  for (int c = 0; c < kCategoryCount; ++c) {
    int count = 0, done = 0;
    for (const DownloadInfo& i : model_.all()) {
      if (static_cast<int>(DownloadModel::categoryOf(i)) != c) continue;
      ++count;
      done += i.state == State::Finished;
    }
    out << QVariantMap{{"index", c},
                       {"name", qs(categoryName(static_cast<Category>(c)))},
                       {"icon", icons[c]},
                       {"count", count},
                       {"done", done}};
  }
  return out;
}

QString Backend::speedText() const {
  double sum = 0;
  bool any = false;
  for (const DownloadInfo& i : model_.all())
    if (i.state == State::Downloading) sum += i.bytesPerSec, any = true;
  return any ? qs(sizeText(sum)) + "/sn" : QString();
}

// --- Ayarlar ---

void Backend::loadFolderSettings() {
  std::lock_guard lock(folderMutex_);
  baseFolder_ = downloadFolder().toStdString();
  sortIntoFolders_ = sortIntoFolders();
  rules_.clear();
  for (const auto& v : folderRules())
    rules_.emplace_back(v.toMap()["site"].toString().toStdString(), v.toMap()["folder"].toString().toStdString());
}

std::filesystem::path Backend::folderFor(const std::string& name, const std::string& mimeType,
                                         const std::vector<std::string>& urls) const {
  std::lock_guard lock(folderMutex_);
  for (const std::string& url : urls) {
    const std::string host = QUrl(qs(url)).host().toLower().toStdString();
    for (const auto& [site, folder] : rules_)
      if (host == site || host.ends_with("." + site)) return folder;
  }
  return sortIntoFolders_ ? baseFolder_ / categoryName(kepce::categoryOf(name, mimeType)) : baseFolder_;
}

QVariantList Backend::folderRules() const { return settings_.value("siteKlasorleri").toList(); }

QString Backend::siteOf(const QString& url) const { return History::siteOf(cleanUrl(url)); }

QString Backend::setFolderRule(const QString& text, const QString& folder) {
  // "https://www.ornek.com/sayfa" yazılsa da olur.
  const QString typed = text.trimmed().toLower();
  QString site = QUrl(typed.contains("://") ? typed : "https://" + typed).host();
  if (site.startsWith("www.")) site.remove(0, 4);
  if (!site.contains('.') && site != "localhost") return "Siteyi ornek.com gibi yaz.";
  const QString path = folder.startsWith("file:") ? QUrl(folder).toLocalFile() : folder;
  if (!path.isEmpty() && !QDir::isAbsolutePath(path)) return "Geçerli bir klasör seç.";
  QVariantList rules = folderRules();
  rules.removeIf([&](const QVariant& v) { return v.toMap()["site"] == site; });
  if (!path.isEmpty()) rules << QVariantMap{{"site", site}, {"folder", path}};
  // Özel olan (dl.ornek.com) genelden (ornek.com) önce denensin.
  std::ranges::stable_sort(rules, [](const QVariant& a, const QVariant& b) {
    return a.toMap()["site"].toString().size() > b.toMap()["site"].toString().size();
  });
  settings_.setValue("siteKlasorleri", rules);
  loadFolderSettings();
  emit settingsChanged();
  return {};
}

// --- Geçmiş ---

QString Backend::videoVariant(const VideoRequest& r) { return QString("%1 %2-%3").arg(r.quality).arg(r.clipStart).arg(r.clipEnd) + r.audioTrack + r.subtitleLang; }

void Backend::recordFinished(const DownloadInfo& i, bool useFileTime) {
  if (!history_) return;
  const QFileInfo file(qs(i.finalPath.string()));
  const QDateTime now = clock_(), written = file.lastModified();
  history_->add({useFileTime && written.isValid() && written < now ? written : now,
                 History::keyOf(qs(i.url), i.video ? videoVariant(videos_->request(i.id)) : QString()), file.fileName(), file.filePath(),
                 History::siteOf(qs(i.url)), static_cast<qint64>(i.size), static_cast<int>(DownloadModel::categoryOf(i))});
}

QVariantMap Backend::previousDownload(const QString& text, const QString& quality, const QString& from, const QString& to) const {
  VideoRequest r;
  r.quality = quality;
  r.clipStart = from.trimmed().isEmpty() ? 0 : parseTime(from);
  r.clipEnd = to.trimmed().isEmpty() ? 0 : parseTime(to);
  const auto* e = history_->find(History::keyOf(cleanUrl(text), quality.isEmpty() ? QString() : videoVariant(r)));
  if (!e) return {};
  return {{"name", e->name}, {"date", QLocale(QLocale::Turkish).toString(e->time.date(), "d MMMM yyyy")}, {"path", e->path},
          {"exists", QFileInfo::exists(e->path)}};
}

QString Backend::openPrevious(const QString& url, const QString& quality, const QString& from, const QString& to) {
  const QString path = previousDownload(url, quality, from, to)["path"].toString();
  if (!QFileInfo::exists(path)) return kFileGone;
  return QDesktopServices::openUrl(QUrl::fromLocalFile(path)) ? QString() : "Dosyayı açacak uygulama bulunamadı.";
}

QVariantMap Backend::monthSummary(int monthsAgo) const {
  const QDate today = clock_().date(), first = QDate(today.year(), today.month(), 1).addMonths(-std::max(0, monthsAgo));
  QVariantMap out = history_->month(first);
  out["hasOlder"] = history_->hasBefore(first);
  return out;
}

void Backend::clearHistory() { history_->clear(); }

QString Backend::downloadFolder() const {
  return settings_.value("klasor", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
}
void Backend::setDownloadFolder(const QString& folder) {
  const QString path = folder.startsWith("file:") ? QUrl(folder).toLocalFile() : folder;
  if (!QDir::isAbsolutePath(path) || path == downloadFolder()) return;
  settings_.setValue("klasor", path);
  loadFolderSettings();
  emit settingsChanged();
}
bool Backend::sortIntoFolders() const { return settings_.value("kategoriKlasorleri", true).toBool(); }
void Backend::setSortIntoFolders(bool on) {
  settings_.setValue("kategoriKlasorleri", on);
  loadFolderSettings();
  emit settingsChanged();
}
int Backend::maxActive() const { return std::clamp(settings_.value("ayniAnda", 3).toInt(), 1, 10); }
void Backend::setMaxActive(int count) {
  settings_.setValue("ayniAnda", count);
  engine_->setMaxActive(maxActive());
  emit settingsChanged();
}
int Backend::connections() const { return std::clamp(settings_.value("baglanti", 8).toInt(), 1, 32); }
void Backend::setConnections(int count) {
  settings_.setValue("baglanti", count);
  emit settingsChanged();
}
qint64 Backend::rateLimit() const { return std::max<qint64>(0, settings_.value("hizSiniri", 0).toLongLong()); }
void Backend::setRateLimit(qint64 bytesPerSec) {
  settings_.setValue("hizSiniri", bytesPerSec);
  applySpeed();
}

QString Backend::sharePhone(qint64 id) {
  const DownloadInfo* info = model_.find(id);
  if (!info || info->state != State::Finished) return "Önce indirmenin bitmesi gerekiyor.";
  return phone_.start(qs(info->finalPath.string()));
}

bool Backend::autoUpdate() const { return settings_.value("videoIndirici/kendiliginden", false).toBool(); }

void Backend::setAutoUpdate(bool on) {
  settings_.setValue("videoIndirici/kendiliginden", on);
  emit settingsChanged();
  if (on) updater_.check(true);
  updateIfIdle();
}

void Backend::updateIfIdle() {
  if (!autoUpdate() || updater_.busy() || updater_.available().isEmpty() || updater_.available() == failedUpdate_) return;
  if (videos_->running() > 0 || playlist_.loading()) return;
  failedUpdate_ = updater_.available();  // başarırsa zaten önerilmez
  updater_.update();
}

QString Backend::updateAndRetry(qint64 id) {
  if (updater_.busy()) return "Güncelleme sürüyor.";
  if (videos_->running() > 0 || playlist_.loading()) return "Önce inen videoların bitmesini bekle.";
  retryAfterUpdate_ = id;
  updater_.update();
  return {};
}

bool Backend::smartSpeed() const { return settings_.value("akilliHiz/acik", true).toBool(); }
void Backend::setSmartSpeed(bool on) {
  settings_.setValue("akilliHiz/acik", on);
  watchIfNeeded();
  applySpeed();
}
qint64 Backend::slowLimit() const { return std::max<qint64>(65536, settings_.value("akilliHiz/hiz", 1048576).toLongLong()); }
void Backend::setSlowLimit(qint64 bytesPerSec) {
  settings_.setValue("akilliHiz/hiz", bytesPerSec);
  applySpeed();
}

bool Backend::slowed() const {
  return smartSpeed() && activity_ != ActivityWatcher::None && !activityIgnored_ && (rateLimit() == 0 || rateLimit() > slowLimit());
}
qint64 Backend::effectiveRateLimit() const { return slowed() ? slowLimit() : rateLimit(); }
QString Backend::slowReason() const {
  if (!slowed()) return {};
  return activity_ == ActivityWatcher::Game ? "Oyun açık" : "Görüşme sürüyor";
}

void Backend::applySpeed() {
  shareRateLimit();
  emit settingsChanged();
  emit slowChanged();
}

void Backend::ignoreActivity() {
  activityIgnored_ = true;
  applySpeed();
}

void Backend::setActivity(ActivityWatcher::Activity activity) {
  if (activity == ActivityWatcher::None) {
    // Üç yoklama (~9 sn) sessizlik: görüşmede mikrofon kısa süre kapanınca hız gidip gelmesin.
    if (activity_ == ActivityWatcher::None || ++quietChecks_ < 3) return;
    activityIgnored_ = false;
  }
  quietChecks_ = 0;
  if (activity == activity_) return;
  activity_ = activity;
  applySpeed();
}

// İnen bir şey yokken bilgisayar yoklanmaz.
void Backend::watchIfNeeded() {
  if (!watcher_) return;
  const bool downloading = std::ranges::any_of(model_.all(), [](const DownloadInfo& i) { return i.state == State::Downloading; });
  watcher_->setActive(smartSpeed() && downloading);
}

// Sınır, süren videolar ile öteki indirmeler arasında bölüşülür. Videonun payını değiştirmek
// yt-dlp'yi yeniden başlatır; bu yüzden yalnızca video sayısı veya sınır değişince hesaplanır.
void Backend::shareRateLimit() {
  const qint64 limit = effectiveRateLimit();
  const int videos = videos_->running();
  const bool files = std::ranges::any_of(model_.all(), [](const DownloadInfo& i) { return !i.video && i.state == State::Downloading; });
  engine_->setRateLimit(limit ? std::max<qint64>(1, limit / (videos + 1)) : 0);
  if (videos == 0) engine_->setRateLimit(limit);
  videos_->setRateLimit(limit ? std::max<qint64>(1, limit / std::max(1, videos + (files ? 1 : 0))) : 0);
}

// --- İşlemler ---

QString Backend::add(const QString& text, const QString& name, const QString& folder, const QString& when) {
  const QString url = cleanUrl(text);
  if (url.isEmpty()) return kBadLink;
  for (const DownloadInfo& i : model_.all())
    if (i.state != State::Finished && qs(i.url) == url) return "Bu link zaten listede.";

  const QDateTime startAt = nextTime(when);
  if (!startAt.isValid() && !QStringList{"now", "later", "window"}.contains(when)) return kBadTime;

  DownloadRequest request;
  request.url = url.toStdString();
  request.filename = name.trimmed().toStdString();
  request.dir = (folder.startsWith("file:") ? QUrl(folder).toLocalFile() : folder).toStdString();
  request.connections = connections();
  try {
    const State state = when == "later"                                             ? State::Paused
                        : startAt.isValid() || (when == "window" && !mayRunNow()) ? State::Scheduled
                                                                                    : State::Queued;
    const qint64 id = engine_->add(std::move(request), false, state);
    if (when == "now") freed_.insert(id);
    setStartTime(id, startAt);
    // Satır hemen görünsün; motorun sonraki bildirimleri bunu günceller.
    for (DownloadInfo& i : engine_->list()) {
      if (i.id != id) continue;
      i.state = state;
      apply(i);
    }
  } catch (const std::exception& e) {
    return "İndirme kaydedilemedi: " + QString::fromUtf8(e.what());
  }
  return {};
}

void Backend::addFromBrowser(const BrowserDownload& download, BrowserReply reply) {
  const QString url = cleanUrl(download.url);
  if (url.isEmpty()) return reply(0, kBadLink);
  for (const auto& [id, p] : pending_)
    if (p.download.url == url) return reply(0, "Bu link şu an ekleniyor.");
  for (const DownloadInfo& i : model_.all())
    if (i.state != State::Finished && qs(i.url) == url) {
      resume(i.id);
      return reply(i.id, {});
    }

  DownloadRequest request;
  request.url = url.toStdString();
  request.cookie = download.cookie.toStdString();
  request.referer = download.referer.toStdString();
  request.userAgent = download.userAgent.toStdString();
  request.connections = connections();
  try {
    const qint64 id = engine_->add(std::move(request), true);
    auto deadline = std::make_unique<QTimer>();
    deadline->setSingleShot(true);
    connect(deadline.get(), &QTimer::timeout, this, [this, id] { reject(id, "Sunucu yanıt vermedi."); });
    deadline->start(10000);
    pending_[id] = {download, std::move(reply), std::move(deadline)};
    pending_[id].download.url = url;
  } catch (const std::exception& e) {
    reply(0, QString::fromUtf8(e.what()));
  }
}

void Backend::applyPending(const DownloadInfo& info) {
  if (info.state == State::Error) return reject(info.id, qs(errorText(info.error, info.httpStatus)));
  if (info.finalPath.empty()) return;  // sunucu henüz yanıt vermedi

  // Oturum tarayıcıdaki gibi değilse sunucu dosya yerine giriş sayfası gönderebilir.
  const BrowserDownload& expected = pending_[info.id].download;
  const auto isPage = [](const QString& mime) { return mime.startsWith("text/html", Qt::CaseInsensitive); };
  const bool page = isPage(qs(info.mimeType)) && !isPage(expected.mimeType);
  const bool otherSize = expected.size > 0 && info.size >= 0 && expected.size != info.size;
  if (page || otherSize) return reject(info.id, "Sunucu Kepçe'ye başka bir dosya gönderdi.");

  const BrowserReply reply = std::move(pending_[info.id].reply);
  pending_.erase(info.id);
  model_.apply(info);
  const auto* before = history_->find(History::keyOf(qs(info.url)));
  if (!before) before = history_->findFile(qs(info.name), info.size);
  emit browserDownloadStarted(qs(info.name), before ? "Bunu " + QLocale(QLocale::Turkish).toString(before->time.date(), "d MMMM") + " günü de indirmiştin." : QString());
  reply(info.id, {});
  if (info.state == State::Finished) {
      recordFinished(info);
      emit downloadFinished(info.id, qs(info.name));
    }
  // Devam edilemeyen dosyanın bağlantısı kesilirse inen kısım boşa gider; o sürer.
  if (info.state == State::Downloading && !mayRunNow()) {
    if (info.resumable) return hold(info.id);
    freed_.insert(info.id);
  }
  // Sınır aşıldıysa sıraya döner; devam edilemeyen dosya baştan başlayacağı için bırakılır.
  const auto active = std::ranges::count_if(
      model_.all(), [](const DownloadInfo& i) { return !i.video && i.state == State::Downloading; });
  if (info.state == State::Downloading && active > maxActive() && info.resumable) {
    engine_->pause(info.id);
    engine_->resume(info.id);
  }
  summaryTimer_.start();
}

void Backend::reject(qint64 id, const QString& reason) {
  const auto it = pending_.find(id);
  if (it == pending_.end()) return;
  const BrowserReply reply = std::move(it->second.reply);
  it->second.deadline.release()->deleteLater();  // kendi sinyalinin içinden çağrılmış olabilir
  pending_.erase(it);
  removed_.insert(id);
  for (const DownloadInfo& i : engine_->list())
    if (i.id == id && i.state == State::Finished) QFile::remove(qs(i.finalPath.string()));
  engine_->remove(id, true);
  reply(0, reason);
}

QString Backend::refreshUrl(qint64 id, const QString& text) {
  const QString url = cleanUrl(text);
  if (url.isEmpty()) return kBadLink;
  setStartTime(id, {});
  freed_.insert(id);
  engine_->refreshUrl(id, url.toStdString());
  return {};
}

void Backend::pause(qint64 id) {
  setStartTime(id, {});
  freed_.erase(id);
  videos_->contains(id) ? videos_->pause(id) : engine_->pause(id);
}

void Backend::resume(qint64 id) {
  setStartTime(id, {});
  freed_.insert(id);
  start(id);
}

void Backend::restart(qint64 id) {
  setStartTime(id, {});
  freed_.insert(id);
  videos_->contains(id) ? videos_->restart(id) : engine_->restart(id);
}

// --- Zamanlama ---

void Backend::start(qint64 id) { videos_->contains(id) ? videos_->resume(id) : engine_->resume(id); }

void Backend::hold(qint64 id) { videos_->contains(id) ? videos_->pause(id, State::Scheduled) : engine_->hold(id); }

bool Backend::insideWindow(QTime now, QTime start, QTime end) {
  if (start == end) return true;
  return start < end ? now >= start && now < end : now >= start || now < end;
}

bool Backend::windowEnabled() const { return settings_.value("saatler/acik", false).toBool(); }
QString Backend::windowStart() const { return settings_.value("saatler/baslangic", "02:00").toString(); }
QString Backend::windowEnd() const { return settings_.value("saatler/bitis", "07:00").toString(); }
QString Backend::windowText() const { return windowEnabled() ? windowStart() + "–" + windowEnd() : QString(); }

bool Backend::mayRunNow() const {
  return !windowEnabled() || insideWindow(clock_().time(), QTime::fromString(windowStart(), kTime), QTime::fromString(windowEnd(), kTime));
}

void Backend::setWindow(bool enabled, const QString& start, const QString& end) {
  if (!QTime::fromString(start, kTime).isValid() || !QTime::fromString(end, kTime).isValid()) return;
  settings_.setValue("saatler/acik", enabled);
  settings_.setValue("saatler/baslangic", start);
  settings_.setValue("saatler/bitis", end);
  freed_.clear();
  emit settingsChanged();
  checkSchedule();
}

void Backend::checkSchedule() {
  const QDateTime now = clock_();
  std::vector<qint64> due;
  for (const auto& [id, time] : times_)
    if (time <= now) due.push_back(id);
  for (const qint64 id : due) {
    setStartTime(id, {});
    freed_.insert(id);  // kendi saati, genel indirme saatlerinden önce gelir
    start(id);
  }

  const bool open = mayRunNow();
  if (open) freed_.clear();
  std::vector<qint64> toStart, toHold;
  for (const DownloadInfo& i : model_.all()) {
    if (times_.contains(i.id) || freed_.contains(i.id)) continue;
    if (open && i.state == State::Scheduled) toStart.push_back(i.id);
    if (!open && (i.state == State::Downloading || i.state == State::Queued)) toHold.push_back(i.id);
  }
  std::ranges::reverse(toStart);  // önce eklenen önce başlasın
  for (const qint64 id : toStart) start(id);
  for (const qint64 id : toHold) videos_->contains(id) ? videos_->pause(id, State::Scheduled) : engine_->hold(id, true);
  model_.refreshScheduled();
}

void Backend::setStartTime(qint64 id, const QDateTime& time) {
  if (time.isValid()) times_[id] = time;
  else if (times_.erase(id) == 0) return;
  saveTimes();
}

void Backend::saveTimes() const {
  QJsonObject all;
  for (const auto& [id, time] : times_) all[QString::number(id)] = time.toString(Qt::ISODate);
  QSaveFile f(timesPath_);
  if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(all).toJson(QJsonDocument::Compact)), f.commit();
}

QDateTime Backend::nextTime(const QString& text) const {
  const QTime time = QTime::fromString(text, kTime);
  if (!time.isValid()) return {};
  const QDateTime now = clock_();
  const QDateTime today(now.date(), time);
  return today > now ? today : QDateTime(now.date().addDays(1), time);
}

QString Backend::schedule(qint64 id, const QString& time) {
  const DownloadInfo* info = model_.find(id);
  const QDateTime when = nextTime(time);
  if (!info || info->state == State::Finished) return "Bitmiş indirme zamanlanamaz.";
  if (!when.isValid()) return "Geçerli bir saat seç.";
  freed_.erase(id);
  setStartTime(id, when);
  hold(id);
  model_.refreshScheduled();
  return {};
}

// Saat okunuşunun son sözcüğüne göre ek: "sıfır sıfır" okunmaz, tam saatte saat adı okunur.
QString Backend::timeWithSuffix(QTime time) {
  static const char* ones[] = {"da", "de", "de", "te", "te", "te", "da", "de", "de", "da"};
  static const char* tens[] = {"da", "da", "de", "da", "ta", "de"};
  const int n = time.minute() ? time.minute() : time.hour();
  return time.toString(kTime) + "'" + (n % 10 ? ones[n % 10] : tens[n / 10]);
}

QString Backend::nextTimeText(const QString& text) const {
  const QDateTime when = nextTime(text);
  if (!when.isValid()) return {};
  return (when.date() == clock_().date() ? "Bugün " : "Yarın ") + timeWithSuffix(when.time()) + " başlar";
}

QString Backend::scheduleText(qint64 id) const {
  const auto it = times_.find(id);
  if (it == times_.end())
    return windowEnabled() ? timeWithSuffix(QTime::fromString(windowStart(), kTime)) + " başlayacak (indirme saatleri)" : "Zamanlandı";
  const qint64 days = clock_().date().daysTo(it->second.date());
  const QString day = days <= 0 ? "Bugün" : days == 1 ? "Yarın" : QLocale(QLocale::Turkish).toString(it->second.date(), "d MMMM");
  return day + " " + timeWithSuffix(it->second.time()) + " başlayacak";
}

QString Backend::addVideo(const QString& pageUrl, const QString& title, const QString& quality, const QString& when,
                          const QString& from, const QString& to) {
  VideoRequest request;
  request.url = pageUrl;
  request.title = title;
  request.quality = quality;
  request.clipStart = from.trimmed().isEmpty() ? 0 : parseTime(from);
  request.clipEnd = to.trimmed().isEmpty() ? 0 : parseTime(to);
  if (request.clipStart < 0 || request.clipEnd < 0) return "Süreyi 12:30 veya 1:05:00 gibi yaz.";
  if (!to.trimmed().isEmpty() && request.clipEnd == 0) return "Bitiş, başlangıçtan sonra olmalı.";
  return addVideo(std::move(request), when);
}

QString Backend::addVideo(VideoRequest r, const QString& when) {
  r.url = cleanUrl(r.url);
  r.media = cleanUrl(r.media);
  r.referer = cleanUrl(r.referer);
  QStringList others;
  for (const QString& o : std::as_const(r.others))
    if (const QString url = cleanUrl(o); !url.isEmpty() && url != r.media && url != r.url && others.size() < 4) others << url;
  r.others = r.media.isEmpty() ? QStringList() : others;
  r.title = r.title.simplified().left(200);
  r.userAgent = r.userAgent.simplified().left(500);
  r.audioTrack = r.audioTrack.left(200).remove(QRegularExpression("[\\x00-\\x1f]"));
  r.subtitleLang = r.subtitleLang.left(2).toLower();
  if (!r.subtitle.startsWith("WEBVTT") || r.quality == "audio" || r.quality == "subs") r.subtitle.clear();
  if (r.subtitle.isEmpty()) r.subtitleLang.clear();
  else if (r.subtitleLang.isEmpty()) r.subtitleLang = "??";
  if (r.url.isEmpty()) return kBadLink;
  if (!QStringList{"best", "1080", "720", "audio", "subs"}.contains(r.quality)) return "Bilinmeyen kalite seçimi.";
  if (r.quality == "subs") r.clipStart = r.clipEnd = 0;
  if (r.clipStart < 0 || r.clipEnd < 0 || (r.clipEnd > 0 && r.clipEnd <= r.clipStart)) return "Bitiş, başlangıçtan sonra olmalı.";
  const QDateTime startAt = nextTime(when);
  if (!startAt.isValid() && !QStringList{"now", "later", "window"}.contains(when)) return kBadTime;
  if (const qint64 existing = videos_->findUnfinished(r)) {
    resume(existing);
    return {};
  }
  try {
    auto folder = folderFor(r.quality == "audio" ? "a.mp3" : "a.mp4", "", {r.url.toStdString(), r.referer.toStdString()});
    if (!r.subfolder.isEmpty()) folder /= sanitizeFilename(r.subfolder.toStdString());
    const qint64 id = engine_->reserveId();
    if (when == "now") freed_.insert(id);
    setStartTime(id, startAt);
    const bool later = when == "later";
    videos_->add(id, r, qs(folder.string()), later || startAt.isValid() || (when == "window" && !mayRunNow()));
    if (later) videos_->pause(id);
  } catch (const std::exception& e) {
    return "İndirme kaydedilemedi: " + QString::fromUtf8(e.what());
  }
  return {};
}

void Backend::readPlaylist(const QString& url) { playlist_.read(cleanUrl(url)); }
bool Backend::isPlaylist(const QString& url) const { return PlaylistReader::isPlaylist(cleanUrl(url)); }
bool Backend::isOnlyPlaylist(const QString& url) const { return PlaylistReader::isOnlyPlaylist(cleanUrl(url)); }

QString Backend::addPlaylist(const QVariantList& chosen, const QString& quality, const QString& when) {
  const QVariantList entries = playlist_.entries();
  for (qsizetype i = 0; i < entries.size() && i < chosen.size(); ++i) {
    if (!chosen[i].toBool()) continue;
    const QVariantMap e = entries[i].toMap();
    VideoRequest request;
    request.url = e["url"].toString();
    request.title = e["title"].toString();
    request.quality = quality;
    request.subfolder = playlist_.title();
    request.number = static_cast<int>(i) + 1;
    if (const QString error = addVideo(std::move(request), when); !error.isEmpty()) return error;
  }
  return {};
}

int Backend::parseTime(const QString& text) {
  static const QRegularExpression form(R"(^(?:(?:(\d{1,2}):)?(\d{1,3}):)?(\d{1,5})$)");
  const auto m = form.match(text.trimmed());
  if (!m.hasMatch()) return -1;
  const int hours = m.captured(1).toInt(), minutes = m.captured(2).toInt(), seconds = m.captured(3).toInt();
  if (m.hasCaptured(2) && !m.captured(2).isEmpty() && seconds > 59) return -1;
  if (!m.captured(1).isEmpty() && minutes > 59) return -1;
  return hours * 3600 + minutes * 60 + seconds;
}

bool Backend::isVideoPage(const QString& url) const { return VideoJobs::isKnownSite(cleanUrl(url)); }

void Backend::pauseAll() {
  // Durum hemen değişebildiği için önce numaralar toplanır. Önce sıradakiler;
  // yoksa duraklatılanın yerine sıradaki başlar.
  std::vector<qint64> ids;
  for (const State state : {State::Queued, State::Downloading})
    for (const DownloadInfo& i : model_.all())
      if (i.state == state) ids.push_back(i.id);
  for (const qint64 id : ids) pause(id);
}

void Backend::resumeAll() {
  std::vector<qint64> ids;
  for (auto it = model_.all().rbegin(); it != model_.all().rend(); ++it)
    if (it->state == State::Paused) ids.push_back(it->id);
  for (const qint64 id : ids) resume(id);
}

void Backend::remove(qint64 id, bool trashFile) {
  const DownloadInfo* info = model_.find(id);
  if (!info) return;
  if (info->state == State::Finished && trashFile) QFile::moveToTrash(qs(info->finalPath.string()));
  removed_.insert(id);
  setStartTime(id, {});
  videos_->contains(id) ? videos_->remove(id) : engine_->remove(id, true);
  model_.remove(id);
  emit summaryChanged();
}

void Backend::clearFinished(int category) {
  std::vector<qint64> ids;
  for (const DownloadInfo& i : model_.all())
    if (i.state == State::Finished && static_cast<int>(DownloadModel::categoryOf(i)) == category) ids.push_back(i.id);
  for (const qint64 id : ids) remove(id, false);
}

WatchServer::Source Backend::watchSource(qint64 id) const {
  WatchServer::Source out;
  const DownloadInfo* i = model_.find(id);
  if (!i || i->state == State::Error) {
    out.alive = false;
    return out;
  }
  const QString path = qs(i->finalPath.string());
  out.complete = i->state == State::Finished;
  if (i->video) {
    if (out.complete) out.paths << path;
    else out.paths << videos_->partFile(id);
    out.size = out.complete ? i->size : videos_->partSize(id);
    const qint64 written = QFileInfo(out.paths.first()).size();
    out.ready = {{0, out.size >= 0 ? out.size : INT64_MAX, written}};
  } else {
    out.paths << path + kPartSuffix << path;
    if (out.complete) out.paths = {path};
    out.size = i->size;
    out.ready = engine_->watchedSegments(id);
  }
  return out;
}

QString Backend::watch(qint64 id) {
  const DownloadInfo* i = model_.find(id);
  if (!i || !DownloadModel::isWatchable(*i)) return "Bu dosya inerken açılamıyor; bitmesini bekle.";
  const QString name = qs(i->name) + (i->video ? ".mp4" : "");
  const QString player = WatchServer::findPlayer(QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).name());
  if (player.isEmpty()) return "İnerken izlemek için Haruna, mpv veya VLC kurulu olmalı.";
  const bool video = i->video;
  const QString url = watchServer_.open(name, [this, id] { return watchSource(id); }, [this, id, video](qint64 offset) {
    if (!video) engine_->watch(id, offset);
  });
  if (url.isEmpty()) return "Oynatıcı için bağlantı açılamadı.";
  if (!video) engine_->watch(id, 0);
  return QProcess::startDetached(player, {url}) ? QString() : "Oynatıcı açılamadı.";
}

QString Backend::rename(qint64 id, const QString& name) {
  const DownloadInfo* info = model_.find(id);
  if (!info || info->state != State::Finished) return "Yalnızca biten indirmelerin adı değiştirilebilir.";
  const std::filesystem::path from = info->finalPath;
  if (!QFileInfo::exists(qs(from.string()))) return kFileGone;
  QString wanted = name.trimmed();
  const QString suffix = QFileInfo(qs(from.string())).suffix();
  if (!suffix.isEmpty() && wanted.endsWith("." + suffix, Qt::CaseInsensitive)) wanted.chop(suffix.size() + 1);
  if (wanted.trimmed().isEmpty()) return "Bir ad yaz.";
  wanted.replace('/', '-').replace('\\', '-');
  if (!suffix.isEmpty()) wanted += "." + suffix;
  const std::filesystem::path to = from.parent_path() / sanitizeFilename(wanted.toStdString());
  if (to == from) return {};
  if (const int error = sys::renameNoReplace(from, to))
    return error == EEXIST ? "Bu klasörde aynı adda bir dosya var." : "Dosyanın adı değiştirilemedi.";
  history_->moved(qs(from.string()), qs(to.string()));
  videos_->contains(id) ? videos_->setFinalPath(id, to) : engine_->setFinalPath(id, to);
  return {};
}

QString Backend::openFile(qint64 id) {
  const DownloadInfo* info = model_.find(id);
  if (!info) return {};
  const QString path = qs(info->finalPath.string());
  if (!QFileInfo::exists(path)) return kFileGone;
  return QDesktopServices::openUrl(QUrl::fromLocalFile(path)) ? QString() : "Bu dosyayı açacak bir uygulama bulunamadı.";
}

QString Backend::openFolder(qint64 id) {
  const DownloadInfo* info = model_.find(id);
  if (!info) return {};
  const QString path = qs(info->finalPath.string());
  if (!QFileInfo::exists(path)) return kFileGone;
  // Dosya yöneticisi klasörü dosya seçili olarak açar.
#ifdef _WIN32
  QProcess explorer;
  explorer.setProgram("explorer.exe");
  explorer.setNativeArguments("/select,\"" + QDir::toNativeSeparators(path) + "\"");
  if (explorer.startDetached()) return {};
#else
  auto call = QDBusMessage::createMethodCall("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                                             "org.freedesktop.FileManager1", "ShowItems");
  call << QStringList{QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)} << QString();
  if (QDBusConnection::sessionBus().send(call)) return {};
#endif
  return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).path())) ? QString() : "Klasör açılamadı.";
}

QString Backend::openExtensionFolder() const {
  const QString folder = QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../share/kepce/eklenti");
  if (!QDir(folder).exists()) return "Eklenti klasörü bulunamadı; Kepçe kurulmadan çalıştırılıyor olabilir.";
  QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
  return {};
}

QString Backend::clipboardUrl() const { return cleanUrl(QGuiApplication::clipboard()->text()); }
void Backend::copyText(const QString& text) const { QGuiApplication::clipboard()->setText(text); }

QString Backend::suggestedName(const QString& url) const {
  const QString clean = cleanUrl(url);
  return clean.isEmpty() ? QString() : qs(pickFilename("", clean.toStdString()));
}

QString Backend::suggestedFolder(const QString& name, const QString& url) const {
  return QDir::fromNativeSeparators(qs(folderFor(name.toStdString(), "", {cleanUrl(url).toStdString()}).string()));
}
