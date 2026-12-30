#include <unistd.h>

#include "engine_fixture.h"
#include "store.h"
using namespace kepce;
namespace fs = std::filesystem;
static constexpr int64_t M = 1 << 20;
static constexpr int64_t kSize = 8 * M;
// 8 bağlantıyla yaklaşık 2 sn sürer.
static const std::string kSlow = "size=8388608&seed=6&rate=524288";

static int64_t sent(const QJsonArray& log, qsizetype from = 0) {
  int64_t sum = 0;
  for (qsizetype i = from; i < log.size(); ++i) sum += log[i]["sent"].toInteger();
  return sum;
}

class TestEngineResume : public QObject {
  Q_OBJECT
  // İndirmeyi başlatıp ortasında duraklatır.
  static int64_t pausedHalfway(EngineBox& b, const std::string& url) {
    const auto id = b.add(url);
    b.until([&] { return b.info(id).downloaded > M; });
    b.engine->pause(id);
    b.reaches(id, State::Paused);
    return id;
  }
  static fs::path part(const EngineBox& b) { return b.out() / "file.bin.kepce-part"; }

 private slots:
  void pauseAndResume() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow));
    QCOMPARE(b.info(id).activeConnections, 0);
    const auto got = b.info(id).downloaded;
    QVERIFY(got > M && got < kSize);
    QTest::qWait(100);
    const auto requests = s.log().size();
    QTest::qWait(200);
    QCOMPARE(s.log().size(), requests);
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
    QVERIFY2(sent(s.log()) <= kSize + 2 * M, qPrintable(QString::number(sent(s.log()))));
  }
  void survivesKill() {
    TestServer s;
    EngineBox b;
    b.engine.reset();
    QProcess child;
    child.start(CRASH_CHILD, {b.tmp.filePath("db/k.db"), b.tmp.filePath("out"),
                              QString::fromStdString(s.url("size=8388608&seed=6&rate=262144"))});
    QVERIFY(child.waitForStarted());
    QTest::qWait(2300);  // en az bir ara kayıt
    child.kill();
    QVERIFY(child.waitForFinished());
    QVERIFY(fs::exists(part(b)));
    s.set("rate=0");
    QTest::qWait(100);
    const auto before = s.log().size();
    b.start();
    QCOMPARE(b.engine->list().size(), 1u);
    const auto id = b.engine->list()[0].id;
    QVERIFY(b.info(id).downloaded > 0);
    b.engine->resumeInterrupted();
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
    QVERIFY(sent(s.log(), before) < kSize);
  }
  void closingKeepsProgress() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url(kSlow));
    QVERIFY(b.until([&] { return b.info(id).downloaded > M; }));
    b.engine.reset();
    b.start();
    QVERIFY(b.info(id).downloaded > M);
    b.engine->resumeInterrupted();
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
  }
  void pausedStaysPausedAfterRestart() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow));
    b.engine.reset();
    const auto requests = s.log().size();
    b.start();
    b.engine->resumeInterrupted();
    QTest::qWait(300);
    QCOMPARE(b.info(id).state, State::Paused);
    QCOMPARE(s.log().size(), requests);
  }
  void detectsChangedFile_data() {
    QTest::addColumn<QString>("validator");
    QTest::addColumn<QString>("change");
    QTest::addColumn<int>("size");
    QTest::newRow("etag") << "&etag=%22a%22" << "etag=%22b%22&seed=9&rate=0" << int(kSize);
    QTest::newRow("tarih") << "&modified=Tue,%2001%20Dec%202026%2010:00:00%20GMT"
                           << "modified=Wed,%2002%20Dec%202026%2010:00:00%20GMT&seed=9&rate=0" << int(kSize);
    QTest::newRow("zayıf etag") << "&etag=W/%22a%22" << "etag=W/%22b%22&ignore_if_range=1&seed=9&rate=0" << int(kSize);
    QTest::newRow("If-Range bilmeyen sunucu")
        << "&modified=Tue,%2001%20Dec%202026%2010:00:00%20GMT"
        << "modified=Wed,%2002%20Dec%202026%2010:00:00%20GMT&ignore_if_range=1&seed=9&rate=0" << int(kSize);
    QTest::newRow("boyut") << "" << "size=5000000&seed=9&rate=0" << 5000000;
  }
  void detectsChangedFile() {
    QFETCH(QString, validator);
    QFETCH(QString, change);
    QFETCH(int, size);
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow + validator.toStdString()));
    s.set(change.toStdString());
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::RemoteChanged);
    QVERIFY(fs::exists(part(b)));
    b.engine->restart(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(size, 9));
    QCOMPARE(b.files(), QStringList{"file.bin"});
  }
  void weakEtagStillResumes() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(
        b, s.url(kSlow + "&etag=W/%22a%22&modified=Tue,%2001%20Dec%202026%2010:00:00%20GMT"));
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
  }
  void unresumableStartsOver() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url("size=4000000&seed=6&range=0&rate=2000000"));
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(4000000, 6));
    QCOMPARE(b.files(), QStringList{"file.bin"});
  }
  void missingOrDamagedPartFile() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow));
    QVERIFY(::truncate(part(b).c_str(), 1000) == 0);
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::FileError);
    fs::remove(part(b));
    b.engine->refreshUrl(id, s.url(kSlow));
    QVERIFY(b.until([&] { return b.info(id).state == State::Error; }));
    QCOMPARE(b.info(id).error, ErrorCode::FileError);
  }
  void refreshUrlContinues() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow + "&etag=%22a%22"));
    QTest::qWait(100);
    const auto before = s.log().size();
    b.engine->refreshUrl(id, s.url("size=8388608&seed=6&etag=%22a%22&yeni=1"));
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(kSize, 6));
    QVERIFY(sent(s.log(), before) < kSize);
    QVERIFY(s.log().last()["path"].toString().contains("yeni=1"));
  }
  void refreshUrlRejectsOtherFile() {
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow));
    b.engine->refreshUrl(id, s.url("size=7000000&seed=6"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::RemoteChanged);
    QVERIFY(fs::exists(part(b)));
  }
  void refreshUrlKeepsCookieOnItsOwnSite() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url(kSlow), 8, "oturum=gizli");
    QVERIFY(b.until([&] { return b.info(id).downloaded > M; }));
    b.engine->pause(id);
    QVERIFY(b.reaches(id, State::Paused));
    QTest::qWait(100);
    const auto before = s.log().size();
    std::string other = s.url("size=8388608&seed=6");
    other.replace(other.find("127.0.0.1"), 9, "localhost");
    b.engine->refreshUrl(id, other);
    QVERIFY(b.reaches(id, State::Finished));
    const QJsonArray log = s.log();
    QVERIFY(log.size() > before);
    for (qsizetype i = before; i < log.size(); ++i) QVERIFY(!log[i]["headers"].toObject().contains("cookie"));
  }
  void quickResumeOnLimitedServer() {
    TestServer s;
    EngineBox b;
    b.engine.reset();
    b.start(std::chrono::milliseconds(400));
    // Sunucu kapanan bağlantıyı ancak sonraki yazışta (~0,25 sn) fark eder.
    const auto id = b.add(s.url("size=1000000&seed=6&max_conn=1&over_status=403&lag=0.25"));
    QVERIFY(b.until([&] { return b.info(id).downloaded > 200000; }));
    b.engine->pause(id);
    b.engine->resume(id);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(1000000, 6));
  }
  void oldEntryDoesNotTouchNewDownload_data() {
    QTest::addColumn<bool>("resumeOld");
    QTest::newRow("kaldır") << false;
    QTest::newRow("sürdür") << true;
  }
  void oldEntryDoesNotTouchNewDownload() {
    QFETCH(bool, resumeOld);
    TestServer s;
    EngineBox b;
    const auto old = pausedHalfway(b, s.url(kSlow));
    fs::remove(part(b));  // kullanıcı yarım dosyayı elle silmiş
    const auto fresh = b.add(s.url("size=8388608&seed=3&rate=524288"));
    QVERIFY(b.until([&] { return b.info(fresh).downloaded > 0; }));
    if (resumeOld) b.engine->resume(old);
    else b.engine->remove(old, true);
    QVERIFY(b.reaches(fresh, State::Finished));
    QVERIFY(b.content(fresh) == TestServer::body(kSize, 3));
    if (resumeOld) {
      QVERIFY(b.reaches(old, State::Finished));
      QVERIFY(b.content(old) == TestServer::body(kSize, 6));
    }
  }
  void removeDeletesOnlyPartFile() {
    TestServer s;
    EngineBox b;
    const auto done = b.add(s.url("size=1000"));
    QVERIFY(b.reaches(done, State::Finished));
    const auto half = b.add(s.url(kSlow));
    const auto kept = b.add(s.url(kSlow + "&x=1"));
    QVERIFY(b.until([&] { return b.info(half).downloaded > 0 && b.info(kept).downloaded > 0; }));
    QCOMPARE(b.files().size(), 3);
    b.engine->remove(done, true);
    b.engine->remove(half, true);
    b.engine->remove(kept, false);
    QVERIFY(b.until([&] { return b.engine->list().empty() && b.files().size() == 2; }));
    QVERIFY(b.files().contains("file.bin"));
    b.engine.reset();
    b.start();
    QVERIFY(b.engine->list().empty());
  }
  void recoversFromCrashDuringFinish() {
    // Dosya asıl adını almış ama "Bitti" kaydı yazılamadan süreç ölmüş gibi yap.
    TestServer s;
    EngineBox b;
    const auto id = pausedHalfway(b, s.url(kSlow));
    b.engine.reset();
    {
      Store store(b.tmp.filePath("db/k.db").toStdString());
      DownloadRecord r = store.loadAll().at(0);
      r.state = State::Downloading;
      r.segments = {{0, kSize, kSize}};
      store.save(r);
    }
    fs::rename(part(b), b.out() / "file.bin");
    b.start();
    b.engine->resumeInterrupted();
    QVERIFY(b.reaches(id, State::Finished));
    QCOMPARE(b.files(), QStringList{"file.bin"});
  }
};
QTEST_GUILESS_MAIN(TestEngineResume)
#include "test_engine_resume.moc"
