// Disk eşitleme hataları: fdatasync/fsync bu programda sahtesiyle değiştirilir.
#include <sqlite3.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>

#include "engine_fixture.h"
using namespace kepce;
static constexpr int64_t kSize = 4 << 20;

namespace {
std::atomic<int> syncs = 0;       // .kepce-part dosyası için yapılan eşitleme sayısı
std::atomic<int> failAt = 0;      // bu sıradaki eşitleme EIO verir (0: hiçbiri)
std::atomic<bool> loseData = false;  // hata anında diske inmemiş veriyi yok et
std::string dbToInspect;
std::atomic<bool> savedTooEarly = false;

int fakeSync(int fd, long number) {
  char path[4096] = {};
  const std::string link = "/proc/self/fd/" + std::to_string(fd);
  if (::readlink(link.c_str(), path, sizeof path - 1) > 0 && std::string_view(path).ends_with(".kepce-part")) {
    if (!dbToInspect.empty()) {
      sqlite3* db = nullptr;
      sqlite3_stmt* q = nullptr;
      sqlite3_open_v2(dbToInspect.c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
      sqlite3_prepare_v2(db, "SELECT coalesce(sum(pos - begin), 0) FROM segments", -1, &q, nullptr);
      if (sqlite3_step(q) == SQLITE_ROW && sqlite3_column_int64(q, 0) > 0) savedTooEarly = true;
      sqlite3_finalize(q);
      sqlite3_close(db);
    }
    if (++syncs == failAt) {
      if (loseData) {
        struct stat st{};
        ::fstat(fd, &st);
        const std::vector<char> zeros(static_cast<size_t>(st.st_size));
        if (::pwrite(fd, zeros.data(), zeros.size(), 0) < 0) std::abort();
      }
      errno = EIO;
      return -1;
    }
  }
  return static_cast<int>(::syscall(number, fd));
}
}  // namespace
extern "C" int fdatasync(int fd) { return fakeSync(fd, SYS_fdatasync); }
extern "C" int fsync(int fd) { return fakeSync(fd, SYS_fsync); }

class TestEngineSync : public QObject {
  Q_OBJECT
 private slots:
  void init() {
    syncs = 0;
    failAt = 0;
    loseData = false;
    savedTooEarly = false;
    dbToInspect.clear();
  }
  void failureWhileFinishing() {
    TestServer s;
    EngineBox b;
    failAt = 1;
    loseData = true;
    const auto id = b.add(s.url("size=4194304&seed=6"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::FileError);
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
  }
  void failureWhileDownloading() {
    TestServer s;
    EngineBox b;
    failAt = 1;
    loseData = true;
    const auto id = b.add(s.url("size=4194304&seed=6&rate=262144"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::FileError);
    s.set("rate=0");
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
  }
  void returnsToLastGoodSync() {
    TestServer s;
    EngineBox b;
    failAt = 2;
    const auto id = b.add(s.url("size=4194304&seed=6&rate=131072"));
    QVERIFY(b.until([&] { return syncs == 1; }));
    const auto early = b.info(id).downloaded;
    QVERIFY(b.reaches(id, State::Error));
    const auto kept = b.info(id).downloaded;
    QVERIFY2(kept > 0 && kept < early + 800000, qPrintable(QString::number(kept)));
    b.engine.reset();
    b.start();
    QCOMPARE(b.info(id).state, State::Error);
    QCOMPARE(b.info(id).downloaded, kept);
    s.set("rate=0");
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
  }
  void failureWhilePausing() {
    TestServer s;
    EngineBox b;
    failAt = 1;
    loseData = true;
    const auto id = b.add(s.url("size=4194304&seed=6&rate=524288"));
    QVERIFY(b.until([&] { return b.info(id).downloaded > 0; }));
    b.engine->pause(id);
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Error));
    s.set("rate=0");
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
  }
  void progressIsSavedOnlyAfterSync() {
    TestServer s;
    EngineBox b;
    dbToInspect = b.tmp.filePath("db/k.db").toStdString();
    const auto id = b.add(s.url("size=4194304"));
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(syncs > 0);
    QVERIFY(!savedTooEarly);
  }
};
QTEST_GUILESS_MAIN(TestEngineSync)
#include "test_engine_sync.moc"
