#pragma once
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <memory>
#include <thread>

#include "engine.h"
#include "server_fixture.h"

// Geçici klasörde çalışan motor ve bekleme yardımcıları.
struct EngineBox {
  QTemporaryDir tmp;
  std::unique_ptr<kepce::Engine> engine;

  EngineBox() { start(); }
  void start(std::chrono::milliseconds retryDelay = std::chrono::milliseconds(20)) {
    kepce::EngineOptions o;
    o.dbPath = tmp.filePath("db/k.db").toStdString();
    o.retryDelays.assign(5, retryDelay);
    engine = std::make_unique<kepce::Engine>(o);
  }
  std::filesystem::path out() const { return tmp.filePath("out").toStdString(); }
  int64_t add(const std::string& url, int connections = 8, const std::string& cookie = {}) {
    kepce::DownloadRequest r;
    r.url = url;
    r.dir = out();
    r.connections = connections;
    r.cookie = cookie;
    return engine->add(r);
  }
  kepce::DownloadInfo info(int64_t id) const {
    for (const auto& i : engine->list())
      if (i.id == id) return i;
    return {};
  }
  bool until(const std::function<bool()>& done, int ms = 10000) const {
    QElapsedTimer t;
    t.start();
    while (!done()) {
      if (t.elapsed() > ms) return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
  }
  bool reaches(int64_t id, kepce::State s, int ms = 10000) const {
    const bool ok = until([&] { return info(id).state == s; }, ms);
    if (!ok) {
      const auto i = info(id);
      qWarning("durum %d hata %d http %d inen %lld/%lld", int(i.state), int(i.error), i.httpStatus,
               (long long)i.downloaded, (long long)i.size);
    }
    return ok;
  }
  QByteArray content(int64_t id) const {
    QFile f(QString::fromStdString(info(id).finalPath.string()));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<yok>");
  }
  QStringList files() const {
    return QDir(QString::fromStdString(out().string())).entryList(QDir::Files | QDir::Hidden, QDir::Name);
  }
};
