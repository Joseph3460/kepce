#include "phoneshare.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QUrl>
#include <algorithm>

#include "text.h"

namespace {
// KDE Connect'in güvenlik duvarında açılan aralığı (1714-1764). O, dosya için 1739'dan yukarı
// çıkar; çakışmamak için biz sondan başlarız.
constexpr quint16 kFirstPort = 1764, kLastPort = 1750;
constexpr int kMaxConnections = 8;
constexpr qint64 kChunk = 128 * 1024;

QString kdeConnect() { return qEnvironmentVariable("KEPCE_KDECONNECT", "org.kde.kdeconnect"); }  // testler taklidini kullanır
}  // namespace

PhoneShare::PhoneShare(QObject* parent) : QObject(parent) {
  qDBusRegisterMetaType<QMap<QString, QString>>();
  connect(&server_, &QTcpServer::newConnection, this, &PhoneShare::accept);
}

PhoneShare::~PhoneShare() {
  for (auto& [socket, t] : transfers_) socket->disconnect(this);
}

QString PhoneShare::fileName() const { return QFileInfo(path_).fileName(); }

// Yönlendirme tablosunun seçtiği adres; UDP "bağlantısı" hiçbir şey göndermez.
QHostAddress PhoneShare::lanAddress() {
  QUdpSocket probe;
  probe.connectToHost(QHostAddress("192.0.2.1"), 9);
  if (probe.waitForConnected(200) && !probe.localAddress().isLoopback()) return probe.localAddress();
  for (const QHostAddress& a : QNetworkInterface::allAddresses())
    if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.isLinkLocal()) return a;
  return {};
}

QString PhoneShare::start(const QString& path, QHostAddress address) {
  stop();
  if (!QFileInfo(path).isFile()) return "Dosya yerinde değil; taşınmış veya silinmiş olabilir.";
  path_ = path;
  findDevices();
  if (address.isNull()) {
    emit changed();
    return devices_.isEmpty() ? "Bilgisayar bir ağa bağlı değil." : QString();
  }
  for (quint16 port = kFirstPort; port >= kLastPort && !server_.isListening(); --port) server_.listen(address, port);
  if (!server_.isListening()) return "Telefon için boş kapı bulunamadı. Biraz sonra yeniden dene.";
  quint32 random[4];
  QRandomGenerator::system()->fillRange(random);
  token_ = QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(random), sizeof random).toHex());
  url_ = QString("http://%1:%2/%3").arg(address.toString()).arg(server_.serverPort()).arg(token_);
  setStatus("waiting", 0);
  return {};
}

void PhoneShare::stop() {
  server_.close();
  url_.clear();
  token_.clear();
  devices_.clear();
  setStatus({}, 0);
}

void PhoneShare::setStatus(const QString& status, double progress) {
  status_ = status;
  progress_ = progress;
  emit changed();
}

PhoneShare::Range PhoneShare::parseRange(const QByteArray& header, qint64 size) {
  Range whole{0, size - 1};
  if (!header.startsWith("bytes=") || header.contains(',')) return whole;
  const QByteArray spec = header.mid(6).trimmed();
  const auto dash = spec.indexOf('-');
  if (dash < 0) return whole;
  bool okFrom = false, okTo = false;
  const qint64 from = spec.left(dash).toLongLong(&okFrom), to = spec.mid(dash + 1).toLongLong(&okTo);
  Range r{0, size - 1, true};
  if (dash == 0) {  // son N bayt
    if (!okTo || to <= 0) return {0, -1, true, false};
    r.from = std::max<qint64>(0, size - to);
    return r;
  }
  if (!okFrom || (!okTo && dash + 1 < spec.size())) return whole;
  r.from = from;
  if (okTo) r.to = std::min(to, size - 1);
  r.valid = r.from < size && r.from <= r.to;
  return r;
}

void PhoneShare::accept() {
  while (QTcpSocket* s = server_.nextPendingConnection()) {
    connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
    if (transfers_.size() >= kMaxConnections) {
      s->abort();
      continue;
    }
    transfers_[s];
    connect(s, &QTcpSocket::readyRead, this, [this, s] {
      Transfer& t = transfers_.at(s);
      if (t.answered) return void(s->readAll());
      t.head += s->read(16384);
      if (t.head.contains("\r\n\r\n")) answer(s, t);
      else if (t.head.size() >= 16384) s->abort();
    });
    connect(s, &QTcpSocket::bytesWritten, this, [this, s] { pump(s); });
    connect(s, &QObject::destroyed, this, [this, s] { transfers_.erase(s); });
    connect(s, &QTcpSocket::disconnected, this, [this, s] {
      const bool unfinished = transfers_.contains(s) && transfers_.at(s).file;
      transfers_.erase(s);
      if (unfinished && status_ == "sending") setStatus("waiting", 0);  // telefon vazgeçti veya yeniden başlayacak
    });
    QTimer::singleShot(15000, s, [this, s] {
      if (transfers_.contains(s) && !transfers_.at(s).answered) s->abort();
    });
  }
}

QByteArray PhoneShare::page() const {
  const QString size = QString::fromStdString(kepce::sizeText(static_cast<double>(QFileInfo(path_).size())));
  return QString(R"(<!doctype html><html lang="tr"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Kepçe</title><style>:root{color-scheme:light dark}body{font:18px/1.45 system-ui,sans-serif;margin:0;padding:15vh 24px 24px;text-align:center}
b{display:block;overflow-wrap:anywhere}p{opacity:.75;margin:6px 0 28px}a{display:block;max-width:340px;margin:auto;padding:16px;border-radius:14px;
background:#12776f;color:#fff;text-decoration:none;font-weight:600}</style><b>%1</b><p>%2</p><a href="/%3/dosya">İndir</a></html>)")
      .arg(fileName().toHtmlEscaped(), size, token_)
      .toUtf8();
}

void PhoneShare::answer(QTcpSocket* s, Transfer& t) {
  t.answered = true;
  const QList<QByteArray> lines = t.head.split('\n');
  const QList<QByteArray> request = lines[0].trimmed().split(' ');
  const bool head = request[0] == "HEAD";
  const QByteArray path = request.value(1), root = "/" + token_.toLatin1();
  const auto reply = [&](const char* status, const QByteArray& headers, const QByteArray& body = {}) {
    s->write(QByteArray("HTTP/1.1 ") + status + "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n" + headers);
    if (!headers.contains("Content-Length")) s->write("Content-Length: " + QByteArray::number(body.size()) + "\r\n");
    s->write("\r\n");
    if (!head) s->write(body);
  };
  if (request[0] != "GET" && !head) {
    reply("405 Method Not Allowed", "");
    return s->disconnectFromHost();
  }
  if (token_.isEmpty() || (path != root && path != root + "/dosya")) {
    reply("404 Not Found", "");
    return s->disconnectFromHost();
  }
  if (path == root) {
    reply("200 OK", "Content-Type: text/html; charset=utf-8\r\n", page());
    return s->disconnectFromHost();
  }
  auto file = std::make_unique<QFile>(path_);
  if (!file->open(QIODevice::ReadOnly)) {
    reply("410 Gone", "");
    return s->disconnectFromHost();
  }
  QByteArray rangeHeader;
  for (const QByteArray& line : lines)
    if (line.toLower().startsWith("range:")) rangeHeader = line.mid(6).trimmed();
  const qint64 size = file->size();
  const Range r = parseRange(rangeHeader, size);
  if (!r.valid) {
    reply("416 Range Not Satisfiable", "Content-Range: bytes */" + QByteArray::number(size) + "\r\n");
    return s->disconnectFromHost();
  }
  QByteArray headers = "Accept-Ranges: bytes\r\nContent-Type: " + QMimeDatabase().mimeTypeForFile(path_).name().toLatin1() +
                       "\r\nContent-Disposition: attachment; filename*=UTF-8''" + QUrl::toPercentEncoding(fileName()) +
                       "\r\nContent-Length: " + QByteArray::number(r.to - r.from + 1) + "\r\n";
  if (r.partial)
    headers += "Content-Range: bytes " + QByteArray::number(r.from) + "-" + QByteArray::number(r.to) + "/" + QByteArray::number(size) + "\r\n";
  reply(r.partial ? "206 Partial Content" : "200 OK", headers);
  if (head) return s->disconnectFromHost();
  file->seek(r.from);
  t.left = r.to - r.from + 1;
  t.end = r.to + 1;
  t.file = std::move(file);
  if (url_.size()) setStatus("sending", 0);
  pump(s);
}

void PhoneShare::pump(QTcpSocket* s) {
  const auto it = transfers_.find(s);
  if (it == transfers_.end() || !it->second.file) return;
  Transfer& t = it->second;
  while (t.left > 0 && s->bytesToWrite() < 4 * kChunk) {
    const QByteArray data = t.file->read(std::min(kChunk, t.left));
    if (data.isEmpty()) return s->abort();  // dosya bu arada kısaldı veya okunamıyor
    t.left -= data.size();
    s->write(data);
  }
  const qint64 size = t.file->size();
  const bool finished = t.left == 0 && s->bytesToWrite() == 0;
  const double progress = size > 0 ? static_cast<double>(t.end - t.left - s->bytesToWrite()) / static_cast<double>(size) : 1;
  const bool wholeSent = finished && t.end == size;
  if (finished) {
    t.file.reset();
    s->disconnectFromHost();
  }
  if (url_.isEmpty()) return;  // pencere kapandı; aktarım sessizce tamamlanır
  if (wholeSent) setStatus("done", 1);
  else if (status_ == "sending" && progress - progress_ >= 0.005) setStatus("sending", progress);
}

// --- KDE Connect ---

void PhoneShare::findDevices() {
#ifdef _WIN32
  return;  // Qt burada oturum veri yolu bulamayınca kendisi bir dbus-daemon başlatır; yalnızca QR sunulur
#endif
  const auto bus = QDBusConnection::sessionBus();
  const QString service = kdeConnect();
  if (!bus.isConnected() || !bus.interface()->isServiceRegistered(service)) return;  // çalışmıyorsa başlatmayız
  auto call = QDBusMessage::createMethodCall(service, "/modules/kdeconnect", "org.kde.kdeconnect.daemon", "deviceNames");
  call << true << true;  // ulaşılabilir ve eşleşmiş
  auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, 2000), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, path = path_](QDBusPendingCallWatcher* w) {
    w->deleteLater();
    const QDBusPendingReply<QMap<QString, QString>> reply = *w;
    if (reply.isError() || path != path_) return;
    devices_.clear();
    const auto names = reply.value();
    for (auto it = names.begin(); it != names.end(); ++it) devices_ << QVariantMap{{"id", it.key()}, {"name", it.value()}};
    emit changed();
  });
}

void PhoneShare::sendTo(const QString& deviceId) {
  static const QRegularExpression safe("^[A-Za-z0-9_-]+$");
  if (!safe.match(deviceId).hasMatch() || path_.isEmpty()) return emit handedOver("Telefon bulunamadı.");
  auto call = QDBusMessage::createMethodCall(kdeConnect(), "/modules/kdeconnect/devices/" + deviceId + "/share",
                                             "org.kde.kdeconnect.device.share", "shareUrl");
  call << QUrl::fromLocalFile(path_).toString(QUrl::FullyEncoded);
  auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
    w->deleteLater();
    emit handedOver(w->isError() ? QString("KDE Connect gönderemedi. Telefon açık ve aynı ağda mı?") : QString());
  });
}
