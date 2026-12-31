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

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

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
  QProcess kepce;
  kepce.setProgram(QCoreApplication::applicationDirPath() + "/kepce");
  kepce.setArguments({"--background"});
#ifdef _WIN32
  // Tarayıcı köprüyü kapatınca Kepçe de kapanmasın.
  kepce.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_BREAKAWAY_FROM_JOB; });
  bool opened = kepce.startDetached();
  if (!opened) {  // tarayıcı ayrılmaya izin vermiyor
    kepce.setCreateProcessArgumentsModifier({});
    opened = kepce.startDetached();
  }
  if (!opened) return false;
#else
  if (!kepce.startDetached()) return false;
#endif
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
#ifdef _WIN32
  ::_setmode(0, _O_BINARY);  // yoksa Windows satır sonlarını değiştirip iletileri bozar
  ::_setmode(1, _O_BINARY);
#endif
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
