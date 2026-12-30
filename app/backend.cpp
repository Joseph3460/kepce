#include "backend.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include "filename.h"
#include "text.h"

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

constexpr const char* kBadLink = "Geçerli bir link yapıştır (http:// veya https:// ile başlamalı).";

}  // namespace

Backend::Backend(const QString& dbPath, const QString& settingsPath, QObject* parent)
    : QObject(parent), settings_(settingsPath, QSettings::IniFormat) {
  filter_.setSourceModel(&model_);
  loadFolderSettings();
  summaryTimer_.setSingleShot(true);
  summaryTimer_.setInterval(100);
  connect(&summaryTimer_, &QTimer::timeout, this, &Backend::summaryChanged);

  EngineOptions options;
  options.dbPath = dbPath.toStdString();
  options.chooseDir = [this](const std::string& name, const std::string& mime) { return folderFor(name, mime); };
  options.onUpdate = [this](const DownloadInfo& info) {
    QMetaObject::invokeMethod(this, [this, info] { apply(info); }, Qt::QueuedConnection);
  };
  engine_ = std::make_unique<Engine>(std::move(options));
  for (const DownloadInfo& info : engine_->list()) model_.apply(info);
  engine_->setMaxActive(maxActive());
  engine_->setRateLimit(rateLimit());
  engine_->resumeInterrupted();
}

Backend::~Backend() { engine_.reset(); }

void Backend::apply(const DownloadInfo& info) {
  if (removed_.contains(info.id)) return;
  if (pending_.contains(info.id)) return applyPending(info);
  const State before = model_.apply(info);
  if (before != info.state) {
    if (info.state == State::Finished) emit downloadFinished(info.id, qs(info.name));
    if (info.state == State::Error) emit downloadFailed(info.id, qs(info.name), qs(errorText(info.error, info.httpStatus)));
  }
  if (!summaryTimer_.isActive()) summaryTimer_.start();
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
    const auto count = std::ranges::count_if(
        model_.all(), [&](const DownloadInfo& i) { return static_cast<int>(DownloadModel::categoryOf(i)) == c; });
    out << QVariantMap{{"index", c},
                       {"name", qs(categoryName(static_cast<Category>(c)))},
                       {"icon", icons[c]},
                       {"count", static_cast<int>(count)}};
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
}

std::filesystem::path Backend::folderFor(const std::string& name, const std::string& mimeType) const {
  std::lock_guard lock(folderMutex_);
  return sortIntoFolders_ ? baseFolder_ / categoryName(kepce::categoryOf(name, mimeType)) : baseFolder_;
}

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
  engine_->setRateLimit(rateLimit());
  emit settingsChanged();
}

// --- İşlemler ---

QString Backend::add(const QString& text, const QString& name, const QString& folder, bool startNow) {
  const QString url = cleanUrl(text);
  if (url.isEmpty()) return kBadLink;
  for (const DownloadInfo& i : model_.all())
    if (i.state != State::Finished && qs(i.url) == url) return "Bu link zaten listede.";

  DownloadRequest request;
  request.url = url.toStdString();
  request.filename = name.trimmed().toStdString();
  request.dir = (folder.startsWith("file:") ? QUrl(folder).toLocalFile() : folder).toStdString();
  request.connections = connections();
  try {
    const qint64 id = engine_->add(std::move(request));
    if (!startNow) engine_->pause(id);
    // Satır hemen görünsün; motorun sonraki bildirimleri bunu günceller.
    for (DownloadInfo& i : engine_->list()) {
      if (i.id != id) continue;
      i.state = startNow ? State::Queued : State::Paused;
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
      engine_->resume(i.id);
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
  emit browserDownloadStarted(qs(info.name));
  reply(info.id, {});
  if (info.state == State::Finished) emit downloadFinished(info.id, qs(info.name));
  // Sınır aşıldıysa sıraya döner; devam edilemeyen dosya baştan başlayacağı için bırakılır.
  const auto active = std::ranges::count(model_.all(), State::Downloading, &DownloadInfo::state);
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
  engine_->refreshUrl(id, url.toStdString());
  return {};
}

void Backend::pause(qint64 id) { engine_->pause(id); }
void Backend::resume(qint64 id) { engine_->resume(id); }
void Backend::restart(qint64 id) { engine_->restart(id); }

void Backend::pauseAll() {
  // Önce sıradakiler; yoksa duraklatılanın yerine sıradaki başlar.
  for (const DownloadInfo& i : model_.all())
    if (i.state == State::Queued) engine_->pause(i.id);
  for (const DownloadInfo& i : model_.all())
    if (i.state == State::Downloading) engine_->pause(i.id);
}

void Backend::resumeAll() {
  for (auto it = model_.all().rbegin(); it != model_.all().rend(); ++it)
    if (it->state == State::Paused) engine_->resume(it->id);
}

void Backend::remove(qint64 id, bool trashFile) {
  const DownloadInfo* info = model_.find(id);
  if (!info) return;
  if (info->state == State::Finished && trashFile) QFile::moveToTrash(qs(info->finalPath.string()));
  engine_->remove(id, true);
  removed_.insert(id);
  model_.remove(id);
  emit summaryChanged();
}

void Backend::clearFinished() {
  std::vector<qint64> ids;
  for (const DownloadInfo& i : model_.all())
    if (i.state == State::Finished) ids.push_back(i.id);
  for (const qint64 id : ids) remove(id, false);
}

QString Backend::openFile(qint64 id) {
  const DownloadInfo* info = model_.find(id);
  if (!info) return {};
  const QString path = qs(info->finalPath.string());
  if (!QFileInfo::exists(path)) return "Dosya yerinde yok; taşınmış veya silinmiş olabilir.";
  return QDesktopServices::openUrl(QUrl::fromLocalFile(path)) ? QString() : "Bu dosyayı açacak bir uygulama bulunamadı.";
}

void Backend::openFolder(qint64 id) {
  const DownloadInfo* info = model_.find(id);
  if (!info) return;
  const QString path = qs(info->finalPath.string());
  if (QFileInfo::exists(path)) {
    // Dosya yöneticisi klasörü dosya seçili olarak açar.
    auto call = QDBusMessage::createMethodCall("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                                               "org.freedesktop.FileManager1", "ShowItems");
    call << QStringList{QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)} << QString();
    if (QDBusConnection::sessionBus().send(call)) return;
  }
  QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).path()));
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

QString Backend::suggestedFolder(const QString& name) const { return qs(folderFor(name.toStdString(), "").string()); }
