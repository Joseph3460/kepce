#pragma once
#include <QObject>
#include <QProcess>
#include <QVariantMap>
#include <atomic>
#include <memory>
#include <thread>

// Dosya bozuk mu? Arşivlerin kendi sağlama toplamı, video ve sesin akışı denetlenir; ayrıca
// sitelerin verdiği MD5/SHA değerleriyle karşılaştırmak için özetler hesaplanır.
class FileChecker : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
  Q_PROPERTY(bool running READ running NOTIFY changed)
  Q_PROPERTY(double progress READ progress NOTIFY changed)
  // "": sürüyor, "ok", "bad", "maybe" (sorun olabilir), "unknown" (kendi içinden denetlenemez), "locked" (şifreli)
  Q_PROPERTY(QString verdict READ verdict NOTIFY changed)
  Q_PROPERTY(QString sha256 READ sha256 NOTIFY changed)
 public:
  using QObject::QObject;
  ~FileChecker() override;

  QString start(const QString& path);  // sorun varsa metni
  Q_INVOKABLE void stop();
  // Kullanıcının yapıştırdığı özet: "" (boş veya henüz hesaplanmadı), "match", "different", "invalid"
  Q_INVOKABLE QString compare(const QString& expected) const;

  QString fileName() const;
  bool running() const { return hashing_ || tool_; }
  double progress() const { return progress_; }
  QString verdict() const { return verdict_; }
  QString sha256() const { return hashes_.value(64).toString(); }

 signals:
  void changed();

 private:
  void startTool();
  void startHashing();

  QString path_, verdict_;
  double progress_ = 0;
  bool hashing_ = false;
  QMap<int, QVariant> hashes_;  // onaltılık uzunluk -> özet (32 MD5, 40 SHA-1, 64 SHA-256, 128 SHA-512)
  std::unique_ptr<QProcess> tool_;
  std::jthread worker_;
};
