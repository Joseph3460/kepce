#pragma once
#include <QObject>
#include <QProcess>
#include <QVariantList>
#include <memory>

// Bir oynatma listesindeki videoların adlarını yt-dlp'den okur; hiçbir şey indirmez.
class PlaylistReader : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool loading READ loading NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString title READ title NOTIFY changed)
  Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)  // {url, title, duration}
  Q_PROPERTY(bool truncated READ truncated NOTIFY changed)      // kMaxEntries aşıldı
 public:
  static constexpr int kMaxEntries = 300;
  using QObject::QObject;
  ~PlaylistReader() override;

  void read(const QString& url);
  Q_INVOKABLE void cancel();
  bool loading() const { return process_ != nullptr; }
  QString error() const { return error_; }
  QString title() const { return title_; }
  QVariantList entries() const { return entries_; }
  bool truncated() const { return truncated_; }
  void parse(const QByteArray& json);

  static bool isPlaylist(const QString& url);      // liste içeren adres
  static bool isOnlyPlaylist(const QString& url);  // tek bir videoyu göstermeyen liste adresi

 signals:
  void changed();

 private:
  std::unique_ptr<QProcess> process_;
  QString error_, title_;
  QVariantList entries_;
  bool truncated_ = false;
};
