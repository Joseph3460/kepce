// kepce-host: tarayıcı ile Kepçe arasındaki köprü (native messaging).
// Tarayıcı başlatır; stdin/stdout üzerinden 4 bayt uzunluk + JSON konuşur.
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QProcess>
#include <QThread>
#include <cstdint>
#include <cstdio>

#include "ipc.h"

namespace {

bool readMessage(QByteArray& out) {
  uint32_t size = 0;
  if (std::fread(&size, sizeof size, 1, stdin) != 1 || size > Ipc::kMaxMessage) return false;
  out.resize(size);
  return std::fread(out.data(), 1, size, stdin) == size;
}

void writeMessage(const QJsonObject& object) {
  const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
  const auto size = static_cast<uint32_t>(data.size());
  std::fwrite(&size, sizeof size, 1, stdout);
  std::fwrite(data.constData(), 1, size, stdout);
  std::fflush(stdout);
}

// Kepçe kapalıysa arka planda açar ve hazır olmasını bekler.
bool ensureRunning(const QString& socket) {
  if (!Ipc::send(socket, {{"type", "ping"}}, 1000).isEmpty()) return true;
  if (!QProcess::startDetached(QCoreApplication::applicationDirPath() + "/kepce", {"--background"})) return false;
  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < 8000) {
    QThread::msleep(100);
    if (!Ipc::send(socket, {{"type", "ping"}}, 1000).isEmpty()) return true;
  }
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  const QString socket = Ipc::defaultName();
  QByteArray data;
  while (readMessage(data)) {
    const QJsonObject message = QJsonDocument::fromJson(data).object();
    const QString type = message["type"].toString();
    QJsonObject reply;
    if (type == "ping") reply = {{"ok", true}};  // eklenti köprünün kurulu olduğunu denetler
    else if (type != "download" && type != "video" && type != "discard") reply = {{"ok", false}, {"error", "Bilinmeyen ileti"}};
    else if (!ensureRunning(socket)) reply = {{"ok", false}, {"error", "Kepçe açılamadı."}};
    else reply = Ipc::send(socket, message, 15000);
    if (message.contains("ref")) reply["ref"] = message["ref"];
    writeMessage(reply);
  }
  return 0;
}
