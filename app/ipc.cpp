#include "ipc.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QStandardPaths>

namespace {
void write(QLocalSocket* socket, const QJsonObject& object) {
  socket->write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
}
}  // namespace

QString Ipc::defaultName() {
  const QString name = qEnvironmentVariable("KEPCE_SOCKET");  // testler ayrı soket kullanır
  if (!name.isEmpty()) return name;
#ifdef _WIN32
  return "kepce-" + qEnvironmentVariable("USERNAME");
#else
  // Yalnızca ad verilirse Qt kapıyı /tmp'ye koyar; orada başka bir kullanıcı aynı adı önceden alıp çerezleri okuyabilirdi.
  QString folder = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);  // başkasınınsa boş döner
  if (folder.isEmpty()) {
    folder = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/kepce";
    QDir().mkpath(folder);
  }
  return folder + "/kepce.sock";
#endif
}

Ipc::Ipc(Backend& backend, QObject* parent) : QObject(parent), backend_(backend) {
  server_.setSocketOptions(QLocalServer::UserAccessOption);
  connect(&server_, &QLocalServer::newConnection, this, [this] {
    while (QLocalSocket* socket = server_.nextPendingConnection()) {
      connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
      const auto read = [this, socket] {
        while (socket->canReadLine()) handle(socket, socket->readLine());
        if (socket->bytesAvailable() > kMaxMessage) socket->abort();
      };
      connect(socket, &QLocalSocket::readyRead, this, read);
      read();
    }
  });
}

bool Ipc::listen(const QString& name) {
  QLocalServer::removeServer(name);
  return server_.listen(name);
}

void Ipc::handle(QLocalSocket* socket, const QByteArray& line) {
  const QJsonObject m = QJsonDocument::fromJson(line).object();
  const QString type = m["type"].toString();
  if (type == "ping") return write(socket, {{"ok", true}});
  if (type == "show") {
    QStringList urls;
    for (const auto& u : m["urls"].toArray()) urls << u.toString();
    emit showRequested(m["token"].toString(), urls);
    return write(socket, {{"ok", true}});
  }
  if (type == "discard") {
    backend_.remove(m["id"].toInteger(), true);
    return write(socket, {{"ok", true}});
  }
  if (type == "video") {
    const QString error = backend_.addVideo(
        VideoRequest{m["url"].toString(), m["title"].toString(), m["quality"].toString(), m["media"].toString(),
                     m["referer"].toString(), m["userAgent"].toString(), m["cookies"].toArray(),
                     m["clipStart"].toInt(), m["clipEnd"].toInt(), {}, 0, m["audioTrack"].toString(),
                     m["subtitle"].toString(), m["subtitleLang"].toString(), m["audioEmbedded"].toBool(),
                     m["others"].toVariant().toStringList()});
    if (error.isEmpty()) emit backend_.browserDownloadStarted(m["title"].toString());
    return write(socket, {{"ok", error.isEmpty()}, {"error", error}});
  }
  if (type == "download") {
    const BrowserDownload d{m["url"].toString(),       m["cookie"].toString(), m["referer"].toString(),
                            m["userAgent"].toString(), m["mime"].toString(),   m["size"].toInteger(-1)};
    return backend_.addFromBrowser(d, [socket = QPointer(socket)](qint64 id, const QString& error) {
      if (!socket) return;
      if (error.isEmpty()) write(socket, {{"ok", true}, {"id", id}});
      else write(socket, {{"ok", false}, {"error", error}});
    });
  }
  write(socket, {{"ok", false}, {"error", "Bilinmeyen ileti"}});
}

QJsonObject Ipc::send(const QString& name, const QJsonObject& message, int timeoutMs) {
  QLocalSocket socket;
  socket.connectToServer(name);
  if (!socket.waitForConnected(500)) return {};
  write(&socket, message);
  QElapsedTimer timer;
  timer.start();
  while (!socket.canReadLine())
    if (!socket.waitForReadyRead(static_cast<int>(std::max<qint64>(1, timeoutMs - timer.elapsed()))))
      return {{"ok", false}, {"error", "Kepçe yanıt vermedi."}};
  return QJsonDocument::fromJson(socket.readLine()).object();
}
