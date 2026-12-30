#pragma once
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
#include "videojobs.h"

// Arayüzün konuştuğu tek nesne. Yalnızca arayüz iş parçacığında kullanılır.
// Tarayıcı eklentisinden gelen indirme.
struct BrowserDownload {
  QString url, cookie, referer, userAgent;
  QString mimeType;  // tarayıcının gördüğü tür; bilinmiyorsa boş
  qint64 size = -1;  // tarayıcının gördüğü boyut
};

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
  Q_PROPERTY(qint64 rateLimit READ rateLimit WRITE setRateLimit NOTIFY settingsChanged)

 public:
  Backend(const QString& dbPath, const QString& settingsPath, QObject* parent = nullptr);
  ~Backend() override;

  FilterModel* downloads() { return &filter_; }
  QVariantMap counts() const;       // all, active, waiting, done
  QVariantList categories() const;  // {index, name, icon, count}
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
  void setRateLimit(qint64 bytesPerSec);

  using BrowserReply = std::function<void(qint64 id, const QString& error)>;
  // Sunucu yanıtı doğrulanınca reply(id, ""), Kepçe indiremeyecekse reply(0, neden) çağrılır.
  // İkinci durumda listede iz kalmaz; indirmeyi tarayıcı sürdürür.
  void addFromBrowser(const BrowserDownload& download, BrowserReply reply);

  // Sorun varsa kullanıcıya gösterilecek metni, yoksa boş metin döner.
  Q_INVOKABLE QString add(const QString& url, const QString& name = {}, const QString& folder = {}, bool startNow = true);
  Q_INVOKABLE QString addVideo(const QString& pageUrl, const QString& title, const QString& quality);
  QString addVideo(VideoRequest request);  // eklentiden, ek bilgilerle
  Q_INVOKABLE bool isVideoPage(const QString& url) const;  // bilinen video sitesi mi?
  Q_INVOKABLE QString refreshUrl(qint64 id, const QString& url);
  Q_INVOKABLE void pause(qint64 id);
  Q_INVOKABLE void resume(qint64 id);
  Q_INVOKABLE void restart(qint64 id);
  Q_INVOKABLE void pauseAll();
  Q_INVOKABLE void resumeAll();
  // Yarım indirmenin geçici dosyası her zaman silinir; bitmiş dosya ancak istenirse çöpe taşınır.
  Q_INVOKABLE void remove(qint64 id, bool trashFile);
  Q_INVOKABLE void clearFinished();  // dosyalara dokunmaz
  Q_INVOKABLE QString openFile(qint64 id);
  Q_INVOKABLE void openFolder(qint64 id);
  Q_INVOKABLE QString openExtensionFolder() const;
  Q_INVOKABLE QString clipboardUrl() const;  // panoda link yoksa boş
  Q_INVOKABLE void copyText(const QString& text) const;
  Q_INVOKABLE QString suggestedName(const QString& url) const;
  Q_INVOKABLE QString suggestedFolder(const QString& name) const;

 signals:
  void browserDownloadStarted(const QString& name);
  void summaryChanged();
  void settingsChanged();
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
  void reject(qint64 id, const QString& reason);
  std::filesystem::path folderFor(const std::string& name, const std::string& mimeType) const;  // her iş parçacığından
  void loadFolderSettings();
  void shareRateLimit();

  QSettings settings_;
  DownloadModel model_;
  FilterModel filter_;
  std::set<qint64> removed_;
  std::map<qint64, Pending> pending_;  // tarayıcının yanıtını beklediği indirmeler
  QTimer summaryTimer_;
  mutable std::mutex folderMutex_;
  std::filesystem::path baseFolder_;
  bool sortIntoFolders_ = true;
  std::unique_ptr<VideoJobs> videos_;
  std::unique_ptr<kepce::Engine> engine_;  // en son kurulur, en önce yıkılır
};
