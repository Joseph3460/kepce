#pragma once
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <functional>
#include <memory>

// Windows'ta kurulumla gelen yt-dlp'yi günceller. Linux'ta bunu paket yöneticisi yapar.
// Dosyayı yt-dlp'nin kendisi indirir ve özetini doğrular; yeni sürüm çalışmazsa eskisi geri konur.
class ToolUpdater : public QObject {
  Q_OBJECT
 public:
  explicit ToolUpdater(QObject* parent = nullptr);  // yarıda kalmış güncelleme varsa eski dosyayı geri koyar
  ~ToolUpdater() override;

  static bool supported();
  void check(bool force = false);  // yeni sürüm varsa changed(); force değilse saatte en çok bir kez sorar
  void update();                   // bitince finished()
  bool busy() const { return busy_; }
  QString available() const { return available_; }  // yeni sürümün adı; yoksa boş
  QString label() const;                            // "Güncelle (23 MB)"; yeni sürüm yoksa boş

 signals:
  void changed();
  void finished(bool ok);

 private:
  using Done = std::function<void(bool ok, const QString& output)>;
  void run(const QStringList& args, int timeoutMs, Done done);
  void finish(bool ok);
  static QString target();
  static QString backup() { return target() + ".eski"; }

  QNetworkAccessManager network_;
  std::unique_ptr<QProcess> process_;
  QDateTime checkedAt_;
  QString available_;
  qint64 size_ = 0;
  bool checking_ = false, busy_ = false;
};
