#pragma once
#include <QElapsedTimer>
#include <QJsonArray>
#include <QObject>
#include <QProcess>
#include <map>
#include <memory>

#include "engine.h"

// Video sayfalarını yt-dlp ile indirir. Her iş kendi gizli klasöründe çalışır;
// bitince dosya asıl klasöre, var olanın üstüne yazmadan taşınır.
struct VideoRequest {
  QString url;                // video sayfası
  QString title, quality;     // "best", "1080", "720", "audio", "subs" (yalnızca altyazı)
  QString media;              // eklentinin yakaladığı yayın listesi (HLS/DASH), yoksa boş
  QString referer, userAgent;
  QJsonArray cookies;         // {domain, path, secure, expires, name, value}
  int clipStart = 0, clipEnd = 0;  // yalnızca bu saniyeler arası; clipEnd 0 ise sonuna kadar

  QString subfolder;  // oynatma listesinin adı
  int number = 0;     // listedeki sırası; dosya adının başına yazılır

  // Oynatıcıda o an seçili olanlar; bilinmiyorsa boş.
  QString audioTrack;              // yayın listesindeki ses adı
  QString subtitle, subtitleLang;  // WebVTT metni ve dili ("tr"); metin subtitleFile() içinde saklanır
  bool audioEmbedded = false;      // seçili ses görüntünün içinde, ayrıca indirilmez
  QStringList others;              // aynı sürede öteki yayın listeleri; biri görüntü, öteki ses olabilir

  bool isClip() const { return clipStart > 0 || clipEnd > 0; }
};

class VideoJobs : public QObject {
  Q_OBJECT
 public:
  static constexpr int kMaxRunning = 2;

  explicit VideoJobs(const QString& savePath, QObject* parent = nullptr);
  ~VideoJobs() override;  // işleri durdurur, sonraki açılışta sürerler

  void add(qint64 id, const VideoRequest& request, const QString& folder, bool hold = false);
  const VideoRequest& request(qint64 id) const { return jobs_.at(id).request; }  // çerezsiz
  // Tek parça inen videonun büyüyen dosyası; görüntüsü ve sesi ayrı iniyorsa boş.
  QString partFile(qint64 id) const { return jobs_.contains(id) ? jobs_.at(id).part : QString(); }
  qint64 partSize(qint64 id) const { return jobs_.contains(id) ? jobs_.at(id).partSize : -1; }  // bilinmiyorsa -1
  bool contains(qint64 id) const { return jobs_.contains(id); }
  qint64 findUnfinished(const VideoRequest& request) const;  // aynısı bitmemişse numarası, yoksa 0
  void pause(qint64 id, kepce::State target = kepce::State::Paused);  // veya Scheduled
  void resume(qint64 id);
  void restart(qint64 id);
  void setFinalPath(qint64 id, const std::filesystem::path& path);  // bitmiş dosyanın yeni yeri
  void remove(qint64 id);  // yarım dosyaları siler, bitmiş dosyaya dokunmaz
  void setRateLimit(qint64 bytesPerSecPerJob);  // değişirse süren işler yeniden başlar
  int running() const;
  std::vector<kepce::DownloadInfo> list() const;
  void start();  // sıradakileri başlatır

  static QString program();  // yt-dlp yolu; kurulu değilse boş
  static bool isKnownSite(const QString& url);
  static bool mayBeOutdated(const QString& note);  // yt-dlp eskidiği için olabilecek hata mı?
  void setBlocked(bool blocked);  // yt-dlp güncellenirken yeni video başlamaz
  static QString errorText(const QString& stderrText);

 signals:
  void updated(const kepce::DownloadInfo& info);
  void runningChanged();

 private:
  struct Job {
    kepce::DownloadInfo info;
    VideoRequest request;  // çerezler burada tutulmaz, bkz. cookieFile()
    QString folder, file, errors;
    QString firstError;
    QString part;
    qint64 partSize = -1;
    size_t source = 0;  // sources() içinde denenen adres
    // Bazı siteler sesi ayrı yayınlar ama bunu listede belirtmez; yt-dlp o zaman yalnızca görüntüyü indirir.
    enum class Step { Video, Sound, Merge } step = Step::Video;
    QString soundLang;          // ayrıca inen sesin dili ("tur")
    QString video;              // Sound ve Merge adımlarında, inmiş görüntü
    bool videoHasSound = false;  // video'nun içinde ses var; ayrı ses bulunamazsa o kalır
    QString sound;              // görüntü ararken inen ses
    int soundSource = 0;        // soundSources() içinde denenen adres
    bool sizeAnnounced = false;  // yt-dlp toplam boyutu baştan bildirdi
    std::unique_ptr<QProcess> process;
    qint64 finishedBytes = 0, currentBytes = 0;
    QElapsedTimer lastUpdate;
  };
  void launch(Job& job);
  void download(Job& job);  // geçerli adımın yt-dlp işi
  void fetchSound(Job& job, bool videoHasSound);
  static QStringList soundSources(const Job& job);
  void merge(Job& job, QString sound);  // sesi ve altyazıyı videoya koyar; sound boş olabilir
  void run(Job& job, const QString& program, const QStringList& args);
  void stop(Job& job);
  void readLine(Job& job, const QString& line);
  void onFinished(qint64 id, int exitCode, QProcess::ExitStatus status);
  void fail(Job& job, const QString& reason);
  void setState(Job& job, kepce::State state);
  QString workDir(const Job& job) const;
  QString cookieFile(const Job& job) const;
  QString subtitleFile(const Job& job) const;
  static QStringList sources(const Job& job);
  void writeCookies(const Job& job, const QJsonArray& cookies) const;
  void clean(const Job& job) const;
  bool takeSubtitles(Job& job);  // inen altyazıları asıl klasöre taşır; hiç yoksa false
  void save() const;

  QString savePath_;
  std::map<qint64, Job> jobs_;
  qint64 rateLimit_ = 0;
  bool blocked_ = false;
};
