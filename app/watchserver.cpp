#include "watchserver.h"

#include <QMimeDatabase>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QUrl>
#include <algorithm>

#include "phoneshare.h"
#include "sysfile.h"

namespace {
constexpr qint64 kChunk = 256 * 1024;
constexpr int kTickMs = 100;
constexpr size_t kMaxTransfers = 16;
}  // namespace

WatchServer::WatchServer(QObject* parent) : QObject(parent) {
  connect(&server_, &QTcpServer::newConnection, this, &WatchServer::accept);
  timer_.setInterval(kTickMs);
  connect(&timer_, &QTimer::timeout, this, &WatchServer::tick);
}

WatchServer::~WatchServer() {
  for (auto& [socket, t] : transfers_) socket->disconnect(this);
}

QString WatchServer::open(const QString& name, std::function<Source()> source, std::function<void(qint64)> want) {
  if (!server_.isListening() && !server_.listen(QHostAddress::LocalHost)) return {};
  std::erase_if(streams_, [](const auto& s) { return !s.second->source().alive; });
  quint32 random[4];
  QRandomGenerator::system()->fillRange(random);
  const QByteArray token = QByteArray(reinterpret_cast<const char*>(random), sizeof random).toHex();
  streams_[token] = std::make_shared<Stream>(Stream{name, std::move(source), std::move(want)});
  return QString("http://127.0.0.1:%1/%2/%3").arg(server_.serverPort()).arg(QString::fromLatin1(token), QString::fromLatin1(QUrl::toPercentEncoding(name)));
}

qint64 WatchServer::readyUntil(const Source& source, qint64 offset) {
  qint64 until = offset;
  for (const kepce::Segment& s : source.ready) {
    if (s.end <= until) continue;
    if (s.begin > until || s.pos <= until) break;
    until = s.pos;
    if (s.pos < s.end) break;
  }
  return until;
}

QString WatchServer::findPlayer(const QString& mimeType) {
  if (const QString fixed = qEnvironmentVariable("KEPCE_PLAYER"); !fixed.isEmpty()) return QStandardPaths::findExecutable(fixed);
  // Bu oynatıcılar http adresini açar; varsayılan uygulama bunlardan biriyse o yeğlenir.
  QStringList players{"haruna", "mpv", "vlc", "celluloid", "smplayer"};
#ifdef _WIN32
  (void)mimeType;
  QStringList folders;
  for (const char* root : {"ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA"})
    for (const char* app : {"/mpv", "/VideoLAN/VLC", "/Programs/mpv", "/Haruna/bin"}) folders << qEnvironmentVariable(root) + app;
  for (const QString& p : players)
    if (const QString exe = QStandardPaths::findExecutable(p, folders); !exe.isEmpty()) return exe;
#else
  QProcess query;
  query.start("xdg-mime", {"query", "default", mimeType});
  if (query.waitForFinished(1500)) {
    const QString preferred = QString::fromUtf8(query.readAllStandardOutput()).toLower();
    std::ranges::stable_partition(players, [&](const QString& p) { return preferred.contains(p); });
  } else {
    query.kill();
    query.waitForFinished(500);
  }
#endif
  for (const QString& p : players)
    if (const QString exe = QStandardPaths::findExecutable(p); !exe.isEmpty()) return exe;
  return {};
}

void WatchServer::accept() {
  while (QTcpSocket* s = server_.nextPendingConnection()) {
    connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
    if (transfers_.size() >= kMaxTransfers) {
      s->abort();
      continue;
    }
    transfers_[s];
    connect(s, &QTcpSocket::readyRead, this, [this, s] {
      const auto it = transfers_.find(s);
      if (it == transfers_.end()) return;
      if (it->second.stream) return void(s->readAll());
      it->second.head += s->read(16384);
      if (it->second.head.contains("\r\n\r\n")) answer(s, it->second);
      else if (it->second.head.size() >= 16384) s->abort();
    });
    connect(s, &QTcpSocket::bytesWritten, this, [this, s] { pump(s); });
    connect(s, &QTcpSocket::disconnected, this, [this, s] { transfers_.erase(s); });
    connect(s, &QObject::destroyed, this, [this, s] { transfers_.erase(s); });
    timer_.start();
  }
}

void WatchServer::answer(QTcpSocket* s, Transfer& t) {
  const QList<QByteArray> lines = t.head.split('\n');
  const QList<QByteArray> request = lines[0].trimmed().split(' ');
  const auto refuse = [&](const char* status) {
    s->write(QByteArray("HTTP/1.1 ") + status + "\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
    s->disconnectFromHost();
  };
  const bool head = request[0] == "HEAD";
  if (request[0] != "GET" && !head) return refuse("405 Method Not Allowed");
  const auto stream = streams_.find(request.value(1).split('/').value(1));
  if (stream == streams_.end()) return refuse("404 Not Found");
  t.stream = stream->second;
  t.serial = nextSerial_++;
  const Source source = t.stream->source();
  if (!source.alive) return refuse("410 Gone");
  auto file = std::make_unique<QFile>();
  for (const QString& path : source.paths) {
    // QFile'ın kendi açışı Windows'ta biten dosyanın adının değişmesini engellerdi.
    const int fd = kepce::sys::open(path.toStdString(), kepce::sys::Open::ReadOnly);
    if (fd < 0) continue;
    if (file->open(fd, QIODevice::ReadOnly | QIODevice::Unbuffered, QFileDevice::AutoCloseHandle)) break;
    kepce::sys::close(fd);
  }
  if (!file->isOpen()) return refuse("410 Gone");

  const qint64 size = source.size >= 0 ? source.size : source.complete ? file->size() : -1;
  QByteArray headers = "Connection: close\r\nCache-Control: no-store\r\nContent-Type: " +
                       QMimeDatabase().mimeTypeForFile(t.stream->name, QMimeDatabase::MatchExtension).name().toLatin1() + "\r\n";
  QByteArray status = "200 OK";
  if (size >= 0) {
    QByteArray rangeHeader;
    for (const QByteArray& line : lines)
      if (line.toLower().startsWith("range:")) rangeHeader = line.mid(6).trimmed();
    const auto r = PhoneShare::parseRange(rangeHeader, size);
    if (!r.valid) return refuse("416 Range Not Satisfiable");
    t.at = r.from;
    t.end = r.to + 1;
    headers += "Accept-Ranges: bytes\r\nContent-Length: " + QByteArray::number(t.end - t.at) + "\r\n";
    if (r.partial) {
      status = "206 Partial Content";
      headers += "Content-Range: bytes " + QByteArray::number(r.from) + "-" + QByteArray::number(r.to) + "/" + QByteArray::number(size) + "\r\n";
    }
  }
  s->write("HTTP/1.1 " + status + "\r\n" + headers + "\r\n");
  if (head) return s->disconnectFromHost();
  t.file = std::move(file);
  pump(s);
}

void WatchServer::pump(QTcpSocket* s) {
  const auto it = transfers_.find(s);
  if (it == transfers_.end() || !it->second.file) return;
  Transfer& t = it->second;
  if (s->bytesToWrite() >= 4 * kChunk) return;
  const Source source = t.stream->source();
  if (!source.alive) return s->abort();
  const qint64 ready = source.complete ? (t.end >= 0 ? t.end : t.file->size()) : readyUntil(source, t.at);
  const qint64 limit = t.end >= 0 ? std::min(t.end, ready) : ready;
  while (t.at < limit && s->bytesToWrite() < 4 * kChunk) {
    t.file->seek(t.at);
    const QByteArray data = t.file->read(std::min(kChunk, limit - t.at));
    if (data.isEmpty()) return s->abort();
    t.at += data.size();
    s->write(data);
  }
  if ((t.end >= 0 && t.at >= t.end) || (t.end < 0 && source.complete && t.at >= limit)) {
    t.file.reset();
    return s->disconnectFromHost();
  }
  if (t.at < limit) {
    t.waitingAt = -1;
  } else if (t.waitingAt != t.at) {  // oynatıcı inen yerin ucuna geldi
    t.waitingAt = t.at;
    prioritize(t.stream);
  }
}

// Sarma anında eski ve yeni bağlantı kısa süre birlikte açıktır. Eskisinin son isteği yenisinin
// yerini ezerse oynatıcı, dosyanın geri kalanı inene kadar beklerdi.
void WatchServer::prioritize(const std::shared_ptr<Stream>& stream) {
  const Transfer* newest = nullptr;
  for (const auto& [s, t] : transfers_)
    if (t.stream == stream && t.file && t.waitingAt >= 0 && (!newest || t.serial > newest->serial)) newest = &t;
  if (!newest || (stream->wanted && stream->asked == newest->waitingAt)) return;
  stream->wanted = true;
  stream->asked = newest->waitingAt;
  stream->want(stream->asked);
}

void WatchServer::tick() {
  std::vector<QTcpSocket*> sockets;
  for (const auto& [s, t] : transfers_) sockets.push_back(s);
  for (QTcpSocket* s : sockets) pump(s);  // pump tabloyu değiştirebilir
  bool busy = !transfers_.empty();
  for (auto& [token, stream] : streams_) {
    prioritize(stream);
    if (!stream->wanted) continue;
    const bool watched = std::ranges::any_of(transfers_, [&](const auto& t) { return t.second.stream == stream; });
    stream->idleMs = watched ? 0 : stream->idleMs + kTickMs;
    if (stream->idleMs >= kIdleMs) {
      stream->wanted = false;
      stream->idleMs = 0;
      stream->want(-1);  // oynatıcı kapandı; indirme olağan düzenine döner
    } else {
      busy = true;
    }
  }
  if (!busy) timer_.stop();
}
