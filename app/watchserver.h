#pragma once
#include <QFile>
#include <QObject>
#include <QTcpServer>
#include <QTimer>
#include <functional>
#include <map>
#include <memory>

#include "types.h"

// İnmekte olan dosyayı bu bilgisayardaki oynatıcıya verir. Oynatıcı henüz inmemiş bir yeri
// isterse bağlantı bekletilir ve o yerin öne alınması istenir. Dışarıdan ulaşılamaz.
class WatchServer : public QObject {
  Q_OBJECT
 public:
  struct Source {
    QStringList paths;                  // sırayla denenir (bitince adı değişir)
    qint64 size = -1;                   // bilinmiyorsa -1
    std::vector<kepce::Segment> ready;  // begin sırasıyla; [begin, pos) inmiş demektir
    bool complete = false;              // artık büyümeyecek
    bool alive = true;                  // false: silindi veya hata verdi
  };

  explicit WatchServer(QObject* parent = nullptr);
  ~WatchServer() override;
  // want: oynatıcının beklediği yer; kimse izlemiyorsa -1. Boş dönerse kapı açılamamıştır.
  QString open(const QString& name, std::function<Source()> source, std::function<void(qint64)> want);
  static qint64 readyUntil(const Source& source, qint64 offset);  // offset'ten kesintisiz inmiş yerin sonu
  static QString findPlayer(const QString& mimeType);             // kurulu oynatıcı; yoksa boş

  static constexpr int kIdleMs = 15000;

 private:
  struct Stream {
    QString name;
    std::function<Source()> source;
    std::function<void(qint64)> want;
    bool wanted = false;
    qint64 asked = -1;  // en son istenen yer
    int idleMs = 0;
  };
  struct Transfer {
    QByteArray head;
    std::shared_ptr<Stream> stream;
    std::unique_ptr<QFile> file;
    qint64 at = 0, end = -1;  // end -1: boyut bilinmiyor
    qint64 waitingAt = -1;
    quint64 serial = 0;  // büyük olan daha yeni
  };
  void accept();
  void answer(QTcpSocket* socket, Transfer& t);
  void pump(QTcpSocket* socket);
  void tick();
  void prioritize(const std::shared_ptr<Stream>& stream);  // bekleyen en yeni bağlantının yerini ister

  QTcpServer server_;
  QTimer timer_;
  quint64 nextSerial_ = 1;
  std::map<QByteArray, std::shared_ptr<Stream>> streams_;  // gizli ad -> akış
  std::map<QTcpSocket*, Transfer> transfers_;
};
