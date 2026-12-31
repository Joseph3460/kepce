#pragma once
#include <QLocalServer>
#include <QObject>

#include "backend.h"

// İkinci kopyanın ve tarayıcı köprüsünün (kepce-host) bağlandığı yerel soket.
// Her ileti tek satır JSON'dur; her iletiye tek satır yanıt verilir.
//   {"type":"show","token":"...","urls":["..."]}
//   {"type":"download","url":"...","cookie":"...","referer":"...","userAgent":"...","mime":"...","size":123}
//   {"type":"video","url":"...","title":"...","quality":"best|1080|720|audio",
//    "media":"yayın listesi","referer":"...","userAgent":"...","cookies":[...],"clipStart":sn,"clipEnd":sn}
//   {"type":"discard","id":5}   tarayıcı dosyayı kendisi bitirdi, Kepçe'deki kopya gereksiz
//   {"type":"ping"}
class Ipc : public QObject {
  Q_OBJECT
 public:
  static constexpr qint64 kMaxMessage = 1024 * 1024;
  static QString defaultName();

  explicit Ipc(Backend& backend, QObject* parent = nullptr);
  bool listen(const QString& name);

  // Çalışan uygulamaya iletir; uygulama yoksa boş nesne döner.
  static QJsonObject send(const QString& name, const QJsonObject& message, int timeoutMs);

 signals:
  void showRequested(const QString& activationToken, const QStringList& urls);

 private:
  void handle(QLocalSocket* socket, const QByteArray& line);
  Backend& backend_;
  QLocalServer server_;
};
