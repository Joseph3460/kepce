#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>

#include "downloadmodel.h"
#include "activity.h"
#include "filechecker.h"
#include "history.h"
#include "phoneshare.h"
#include "playlist.h"
#include "toolupdater.h"
#include "videojobs.h"
#include "watchserver.h"

// Arayüzün konuştuğu tek nesne. Yalnızca arayüz iş parçacığında kullanılır.
// Tarayıcı eklentisinden gelen indirme.
struct BrowserDownload {
  QString url, cookie, referer, userAgent;
  QString mimeType;  // tarayıcının gördüğü tür; bilinmiyorsa boş
  qint64 size = -1;  // tarayıcının gördüğü boyut
};

class QDBusMessage;

class Backend : public QObject {
  Q_OBJECT
  Q_PROPERTY(FilterModel* downloads READ downloads CONSTANT)
  Q_PROPERTY(QVariantMap counts READ counts NOTIFY summaryChanged)
  Q_PROPERTY(QVariantList categories READ categories NOTIFY summaryChanged)
  Q_PROPERTY(QString speedText READ speedText NOTIFY summaryChanged)
  Q_PROPERTY(QString downloadFolder READ downloadFolder WRITE setDownloadFolder NOTIFY settingsChanged)
  Q_PROPERTY(bool sortIntoFolders READ sortIntoFolders WRITE setSortIntoFolders NOTIFY settingsChanged)
  Q_PROPERTY(int maxActive READ maxActive WRITE setMaxActive NOTIFY settingsChanged)
  Q_PROPERTY(int connections READ connections WRITE setConnections NOTIFY settingsChanged)
  // Günlük indirme saatleri. Kapalıyken windowText boştur.
  Q_PROPERTY(bool windowEnabled READ windowEnabled NOTIFY settingsChanged)
  Q_PROPERTY(QString windowStart READ windowStart NOTIFY settingsChanged)
  Q_PROPERTY(QString windowEnd READ windowEnd NOTIFY settingsChanged)
  Q_PROPERTY(QString windowText READ windowText NOTIFY settingsChanged)
  Q_PROPERTY(PhoneShare* phone READ phone CONSTANT)
  Q_PROPERTY(QVariantList folderRules READ folderRules NOTIFY settingsChanged)  // {site, folder}
  Q_PROPERTY(FileChecker* checker READ checker CONSTANT)
  // Son indirme de bitince bilgisayarı kapatır. Kalıcı değildir; shutdownIn geri sayımdaki saniye, yoksa 0.
  Q_PROPERTY(bool shutdownWhenDone READ shutdownWhenDone WRITE setShutdownWhenDone NOTIFY shutdownChanged)
  Q_PROPERTY(int shutdownIn READ shutdownIn NOTIFY shutdownChanged)
  Q_PROPERTY(PlaylistReader* playlist READ playlist CONSTANT)
  // Oyun veya görüşme sırasında yavaşlama. slowReason: yavaşlatılmışsa nedeni, yoksa boş.
  Q_PROPERTY(bool updaterSupported READ updaterSupported CONSTANT)
  Q_PROPERTY(bool updating READ updating NOTIFY updateChanged)
  Q_PROPERTY(QString updateLabel READ updateLabel NOTIFY updateChanged)
  Q_PROPERTY(bool autoUpdate READ autoUpdate WRITE setAutoUpdate NOTIFY settingsChanged)
  Q_PROPERTY(bool smartSpeed READ smartSpeed WRITE setSmartSpeed NOTIFY settingsChanged)
  Q_PROPERTY(qint64 slowLimit READ slowLimit WRITE setSlowLimit NOTIFY settingsChanged)
  Q_PROPERTY(QString slowReason READ slowReason NOTIFY slowChanged)
  Q_PROPERTY(qint64 rateLimit READ rateLimit WRITE setRateLimit NOTIFY settingsChanged)

 public:
  using Clock = std::function<QDateTime()>;  // testler saati kendileri verir
  Backend(const QString& dbPath, const QString& settingsPath, QObject* parent = nullptr, Clock clock = {});
  ~Backend() override;

  FilterModel* downloads() { return &filter_; }
  QVariantMap counts() const;       // all, active, waiting, done
  QVariantList categories() const;  // {index, name, icon, count, done}
  QString speedText() const;        // inen yoksa boş

  QString downloadFolder() const;
  void setDownloadFolder(const QString& folder);  // yerel yol veya file:// adresi
  bool sortIntoFolders() const;
  void setSortIntoFolders(bool on);
  int maxActive() const;
  void setMaxActive(int count);
  int connections() const;
  void setConnections(int count);
  qint64 rateLimit() const;
  PhoneShare* phone() { return &phone_; }
  static constexpr int kShutdownDelay = 60;  // saniye
  FileChecker* checker() { return &checker_; }
  Q_INVOKABLE QString checkFile(qint64 id);
  bool shutdownWhenDone() const { return shutdownWhenDone_; }
  void setShutdownWhenDone(bool on);
  int shutdownIn() const { return shutdownIn_; }
  void setPowerOff(std::function<void()> powerOff) { powerOff_ = std::move(powerOff); }  // testler için
  // Yalnızca KDE'nin kapatma servisi hiç yoksa doğrudan kapatılır; yavaş yanıtta uygulamaların kaydetme şansı korunur.
  static bool needsDirectPowerOff(const QDBusMessage& reply);
  void shutdownTick();  // saniyede bir
  QVariantList folderRules() const;
  // Bu siteden gelenler hep bu klasöre iner; boş klasör kuralı siler. Sorun varsa metni döner.
  Q_INVOKABLE QString setFolderRule(const QString& site, const QString& folder);
  Q_INVOKABLE QString siteOf(const QString& url) const;
  // Aynısı daha önce indiyse {name, date, path, exists}, yoksa boş.
  Q_INVOKABLE QVariantMap previousDownload(const QString& url, const QString& quality = {}, const QString& from = {},
                                           const QString& to = {}) const;
  Q_INVOKABLE QString openPrevious(const QString& url, const QString& quality = {}, const QString& from = {}, const QString& to = {});
  Q_INVOKABLE QVariantMap monthSummary(int monthsAgo) const;  // bkz. History::month, ek olarak hasOlder
  Q_INVOKABLE void clearHistory();
  PlaylistReader* playlist() { return &playlist_; }
  Q_INVOKABLE void readPlaylist(const QString& url);
  // chosen: playlist.entries ile aynı sırada true/false
  Q_INVOKABLE QString addPlaylist(const QVariantList& chosen, const QString& quality, const QString& when = "now");
  Q_INVOKABLE bool isPlaylist(const QString& url) const;
  Q_INVOKABLE bool isOnlyPlaylist(const QString& url) const;
  Q_INVOKABLE QString sharePhone(qint64 id);  // biten dosyayı telefona açar
  // Video indiricinin (yt-dlp) güncellenmesi; yalnızca Windows'ta.
  bool updaterSupported() const { return ToolUpdater::supported(); }
  bool updating() const { return updater_.busy(); }
  QString updateLabel() const { return updater_.busy() ? QString("Güncelleniyor…") : updater_.label(); }
  bool autoUpdate() const;
  void setAutoUpdate(bool on);
  Q_INVOKABLE QString updateAndRetry(qint64 id);  // başlayamazsa nedeni
  bool smartSpeed() const;
  void setSmartSpeed(bool on);
  qint64 slowLimit() const;
  void setSlowLimit(qint64 bytesPerSec);
  QString slowReason() const;
  qint64 effectiveRateLimit() const;  // 0: sınırsız
  Q_INVOKABLE void ignoreActivity();  // bu oyun/görüşme bitene kadar yavaşlama
  void setActivity(ActivityWatcher::Activity activity);
  void stopWatchingActivity() { watcher_.reset(); }  // testler için
  void setRateLimit(qint64 bytesPerSec);

  using BrowserReply = std::function<void(qint64 id, const QString& error)>;
  // Sunucu yanıtı doğrulanınca reply(id, ""), Kepçe indiremeyecekse reply(0, neden) çağrılır.
  // İkinci durumda listede iz kalmaz; indirmeyi tarayıcı sürdürür.
  void addFromBrowser(const BrowserDownload& download, BrowserReply reply);

  bool windowEnabled() const;
  QString windowStart() const;
  QString windowEnd() const;
  QString windowText() const;
  Q_INVOKABLE void setWindow(bool enabled, const QString& start, const QString& end);  // "SS:dd"
  static bool insideWindow(QTime now, QTime start, QTime end);  // başlangıç dahil, bitiş hariç
  static QString timeWithSuffix(QTime time);                    // "23:00'da"
  // İndirmeyi verilen saate ("SS:dd", geçmişse yarın) bırakır.
  Q_INVOKABLE QString schedule(qint64 id, const QString& time);
  Q_INVOKABLE QString nextTimeText(const QString& time) const;  // "Yarın 08:00'de başlar"
  void checkSchedule();  // zamanı gelenleri başlatır, saat dışında kalanları durdurur

  // when: "now", "later" (elle başlatılır), "window" (indirme saatlerinde) veya "SS:dd".
  // Sorun varsa kullanıcıya gösterilecek metni, yoksa boş metin döner.
  Q_INVOKABLE QString add(const QString& url, const QString& name = {}, const QString& folder = {}, const QString& when = "now");
  Q_INVOKABLE QString addVideo(const QString& pageUrl, const QString& title, const QString& quality, const QString& when = "window",
                               const QString& from = {}, const QString& to = {});  // from/to: "12:30", boşsa baş/son
  static int parseTime(const QString& text);  // "1:02:03", "12:30", "90" -> saniye; bozuksa -1
  QString addVideo(VideoRequest request, const QString& when = "window");  // eklentiden, ek bilgilerle
  Q_INVOKABLE bool isVideoPage(const QString& url) const;  // bilinen video sitesi mi?
  Q_INVOKABLE QString refreshUrl(qint64 id, const QString& url);
  Q_INVOKABLE void pause(qint64 id);
  Q_INVOKABLE void resume(qint64 id);
  Q_INVOKABLE void restart(qint64 id);
  Q_INVOKABLE void pauseAll();
  Q_INVOKABLE void resumeAll();
  // Yarım indirmenin geçici dosyası her zaman silinir; bitmiş dosya ancak istenirse çöpe taşınır.
  Q_INVOKABLE void remove(qint64 id, bool trashFile);
  Q_INVOKABLE void clearFinished(int category);  // yalnızca listeden; dosyalara dokunmaz
  Q_INVOKABLE QString watch(qint64 id);  // inerken oynatıcıda açar; sorun varsa metni
  // Bitmiş dosyanın adını değiştirir; uzantı korunur. Olmazsa nedenini döner.
  Q_INVOKABLE QString rename(qint64 id, const QString& name);
  Q_INVOKABLE QString openFile(qint64 id);
  Q_INVOKABLE QString openFolder(qint64 id);  // dosya yerinde değilse nedenini döner
  Q_INVOKABLE QString openExtensionFolder() const;
  Q_INVOKABLE QString clipboardUrl() const;  // panoda link yoksa boş
  Q_INVOKABLE void copyText(const QString& text) const;
  Q_INVOKABLE QString suggestedName(const QString& url) const;
  Q_INVOKABLE QString suggestedFolder(const QString& name, const QString& url = {}) const;

 signals:
  void browserDownloadStarted(const QString& name, const QString& note = {});  // note: ek bilgi
  void summaryChanged();
  void settingsChanged();
  void slowChanged();
  void updateChanged();
  void updateFinished(const QString& message);
  void shutdownChanged();
  void downloadFinished(qint64 id, const QString& name);
  void downloadFailed(qint64 id, const QString& name, const QString& reason);

 private:
  struct Pending {
    BrowserDownload download;
    BrowserReply reply;
    std::unique_ptr<QTimer> deadline;
  };
  void apply(const kepce::DownloadInfo& info);
  void applyPending(const kepce::DownloadInfo& info);
  void recordFinished(const kepce::DownloadInfo& info, bool useFileTime = false);
  static QString videoVariant(const VideoRequest& request);
  void reject(qint64 id, const QString& reason);
  std::filesystem::path folderFor(const std::string& name, const std::string& mimeType,
                                  const std::vector<std::string>& urls = {}) const;  // her iş parçacığından
  void loadFolderSettings();
  void shareRateLimit();
  bool slowed() const;
  void applySpeed();
  void watchIfNeeded();
  bool mayRunNow() const;  // indirme saatleri kapalı veya şu an içindeyiz
  void hold(qint64 id);
  void start(qint64 id);  // zamanlayıcı adına
  void setStartTime(qint64 id, const QDateTime& time);
  void saveTimes() const;
  QString scheduleText(qint64 id) const;
  QDateTime nextTime(const QString& time) const;  // bozuksa geçersiz

  QSettings settings_;
  DownloadModel model_;
  FilterModel filter_;
  std::set<qint64> removed_;
  std::map<qint64, Pending> pending_;  // tarayıcının yanıtını beklediği indirmeler
  QTimer summaryTimer_, scheduleTimer_;
  bool workLeft() const;  // inen, sıradaki veya saatini bekleyen var
  PhoneShare phone_;
  WatchServer::Source watchSource(qint64 id) const;
  WatchServer watchServer_;
  FileChecker checker_;
  bool shutdownWhenDone_ = false;
  int shutdownIn_ = 0;
  QTimer shutdownTimer_;
  std::function<void()> powerOff_;
  std::unique_ptr<History> history_;
  PlaylistReader playlist_;
  void updateIfIdle();  // "kendiliğinden güncelle" açıksa
  ToolUpdater updater_;
  QTimer updateTimer_;
  qint64 retryAfterUpdate_ = 0;
  QString failedUpdate_;  // çalışmayan sürüm kendiliğinden yeniden denenmez
  std::unique_ptr<ActivityWatcher> watcher_;
  ActivityWatcher::Activity activity_ = ActivityWatcher::None;
  int quietChecks_ = 0;           // art arda "bir şey yok" sayısı
  bool activityIgnored_ = false;
  Clock clock_;
  QString timesPath_;
  std::map<qint64, QDateTime> times_;  // dosyaya özel başlama zamanları
  std::set<qint64> freed_;             // kullanıcının indirme saatleri dışında elle başlattıkları
  mutable std::mutex folderMutex_;
  std::filesystem::path baseFolder_;
  bool sortIntoFolders_ = true;
  std::vector<std::pair<std::string, std::filesystem::path>> rules_;  // folderMutex_ korur
  std::unique_ptr<VideoJobs> videos_;
  std::unique_ptr<kepce::Engine> engine_;  // en son kurulur, en önce yıkılır
};
