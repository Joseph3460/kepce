#include "engine_fixture.h"
using namespace kepce;
static constexpr int64_t M = 1 << 20;

static int maxActive(const QJsonArray& log) {
  int most = 0;
  for (const auto& e : log) most = std::max(most, e.toObject()["active"].toInt());
  return most;
}

class TestEngineParallel : public QObject {
  Q_OBJECT
 private slots:
  void manyConnectionsAreFaster() {
    TestServer s;
    EngineBox b;
    const std::string url = s.url("size=8388608&rate=4194304");
    QElapsedTimer t;
    t.start();
    const auto one = b.add(url, 1);
    QVERIFY(b.reaches(one, State::Finished));
    const qint64 single = t.restart();
    const auto many = b.add(url + "&x=2", 8);
    QVERIFY(b.reaches(many, State::Finished));
    const qint64 parallel = t.elapsed();
    qInfo("1 bağlantı %lld ms, 8 bağlantı %lld ms", single, parallel);
    QVERIFY(parallel * 2 < single);
    QVERIFY(b.content(many) == TestServer::body(8 * M));
  }
  void respectsConnectionLimit_data() {
    QTest::addColumn<int>("asked");
    QTest::addColumn<int>("expected");
    QTest::newRow("3") << 3 << 3;
    QTest::newRow("100 -> 32") << 100 << 32;
    QTest::newRow("0 -> 1") << 0 << 1;
  }
  void respectsConnectionLimit() {
    QFETCH(int, asked);
    QFETCH(int, expected);
    TestServer s;
    EngineBox b;
    // Hiçbir parça bu sürede bitmez; sunucunun geç kapattığı bağlantılar sayımı bozmaz.
    b.add(s.url("size=67108864&rate=1048576"), asked);
    QTest::qWait(1200);
    QCOMPARE(maxActive(s.log()), expected);
    QCOMPARE(s.log().size(), expected);
  }
  void survivesDrops() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=8388608&seed=4&drop_after=300000&drop_times=6"));
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(8 * M, 4));
  }
  void progressResetsRetryCount() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=3000000&drop_after=300000&drop_times=9"), 1);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(3000000));
  }
  void givesUpAfterFiveRetries() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=8388608&drop_after=0"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::Network);
    QCOMPARE(s.log().size(), 6);
  }
  void unresumableDropsAreBounded() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=3000000&range=0&drop_after=300000"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(s.log().size(), 6);
  }
  void unresumableRestartsFromZero() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=3000000&seed=8&range=0&drop_after=300000&drop_times=2"));
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(3000000, 8));
    QCOMPARE(b.files(), QStringList{"file.bin"});
  }
  void retriesServerErrors() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("status=500"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).httpStatus, 500);
    QCOMPARE(s.log().size(), 6);
  }
  void tooManyRequestsHalvesConnections() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=8388608&rate=1572864&max_conn=2&over_status=429"), 8);
    QVERIFY(b.reaches(id, State::Finished, 30000));
    QVERIFY(b.content(id) == TestServer::body(8 * M));
    // İlk reddin ardından Retry-After (1 sn) boyunca yeni istek gitmez.
    double refused = 0;
    int during = 0;
    for (const auto& e : s.log()) {
      if (!refused && e.toObject()["status"].toInt() == 429) refused = e.toObject()["time"].toDouble();
      else if (refused) {
        const double after = e.toObject()["time"].toDouble() - refused;
        if (after > 0.3 && after < 0.95) ++during;
      }
    }
    QVERIFY(refused > 0);
    QCOMPARE(during, 0);
    QVERIFY(s.log().size() < 20);
  }
  void refusedExtraConnectionsDoNotFail() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=8388608&rate=16777216&max_conn=1&over_status=403"));
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(8 * M));
    QVERIFY(s.log().size() < 20);
  }
  void emptyAnswersAreBounded() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=8388608&empty206=1"));
    QVERIFY(b.reaches(id, State::Error, 3000));
    QCOMPARE(b.info(id).error, ErrorCode::BadResponse);
    QCOMPARE(s.log().size(), 6);
  }
  void twoFilesInParallel() {
    TestServer s;
    EngineBox b;
    const auto x = b.add(s.url("size=8388608&seed=1&rate=1048576"));
    const auto y = b.add(s.url("size=8388608&seed=2&rate=1048576"));
    QVERIFY(b.until([&] { return b.info(x).activeConnections > 1 && b.info(y).activeConnections > 1; }));
    QVERIFY(b.reaches(x, State::Finished));
    QVERIFY(b.reaches(y, State::Finished));
    QVERIFY(b.content(x) == TestServer::body(8 * M, 1));
    QVERIFY(b.content(y) == TestServer::body(8 * M, 2));
  }
};
QTEST_GUILESS_MAIN(TestEngineParallel)
#include "test_engine_parallel.moc"
