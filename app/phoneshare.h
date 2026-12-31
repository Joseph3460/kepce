#pragma once
#include <QFile>
#include <QHostAddress>
#include <QObject>
#include <QTcpServer>
#include <QVariantList>
#include <map>
#include <memory>

// Tek bir dosyayı aynı ağdaki telefona verir. Adres her seferinde rastgeledir, yalnızca o dosyayı
// açar ve pencere kapanınca geçersiz olur. Eşleşmiş KDE Connect telefonuna doğrudan da gönderir.
class PhoneShare : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
  Q_PROPERTY(QString url READ url NOTIFY changed)
  Q_PROPERTY(QString status READ status NOTIFY changed)      // "", "waiting", "sending", "done"
  Q_PROPERTY(double progress READ progress NOTIFY changed)   // 0..1
  Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)  // {id, name}: şu an ulaşılabilen telefonlar

 public:
  explicit PhoneShare(QObject* parent = nullptr);
  ~PhoneShare() override;

  QString start(const QString& path, QHostAddress address = lanAddress());  // sorun varsa metni
  Q_INVOKABLE void stop();  // yeni bağlantı almaz; süren aktarım tamamlanır
  Q_INVOKABLE void sendTo(const QString& deviceId);  // KDE Connect ile; sonucu handedOver bildirir

  QString fileName() const;
  QString url() const { return url_; }
  QString status() const { return status_; }
  double progress() const { return progress_; }
  QVariantList devices() const { return devices_; }

  static QHostAddress lanAddress();  // ağ yoksa boş
  struct Range { qint64 from = 0, to = -1; bool partial = false, valid = true; };
  static Range parseRange(const QByteArray& header, qint64 size);  // to dahil

 signals:
  void changed();
  void handedOver(const QString& error);  // boşsa KDE Connect dosyayı aldı

 private:
  struct Transfer {
    QByteArray head;
    std::unique_ptr<QFile> file;
    qint64 left = 0, end = 0;
    bool answered = false;
  };
  void accept();
  void answer(QTcpSocket* socket, Transfer& t);
  void pump(QTcpSocket* socket);
  void setStatus(const QString& status, double progress);
  void findDevices();
  QByteArray page() const;

  QTcpServer server_;
  std::map<QTcpSocket*, Transfer> transfers_;
  QString path_, url_, token_, status_;
  double progress_ = 0;
  QVariantList devices_;
};
