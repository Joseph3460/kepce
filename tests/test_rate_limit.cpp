#include "engine_fixture.h"
#include "rate_limiter.h"
using namespace kepce;
using namespace std::chrono_literals;
static constexpr int64_t M = 1 << 20;

class TestRateLimit : public QObject {
  Q_OBJECT
  static int64_t run(RateLimiter& r, RateLimiter::Clock::time_point& now, int64_t chunk, std::chrono::seconds time) {
    int64_t total = 0;
    for (const auto end = now + time; now < end; now += 1ms)
      while (r.allow(chunk, now)) total += chunk;
    return total;
  }

 private slots:
  void averageMatchesLimit() {
    for (const int64_t chunk : {1000, 16384, 262144}) {
      RateLimiter r;
      r.setLimit(M);
      RateLimiter::Clock::time_point now{1h};
      const auto total = static_cast<double>(run(r, now, chunk, 10s));
      QVERIFY2(total > 9.5 * M && total < 10.5 * M, qPrintable(QString::number(total / M)));
    }
  }
  void idleTimeDoesNotAccumulate() {
    RateLimiter r;
    r.setLimit(M);
    RateLimiter::Clock::time_point now{1h};
    r.allow(1, now);
    now += 1h;
    int64_t burst = 0;
    while (r.allow(1024, now)) burst += 1024;
    QVERIFY(burst > 0 && burst <= M / 4 + 1024);
  }
  void zeroMeansUnlimited() {
    RateLimiter r;
    RateLimiter::Clock::time_point now{1h};
    for (int i = 0; i < 1000; ++i) QVERIFY(r.allow(M, now));
  }
  void sharedByAllDownloads() {
    TestServer s;
    EngineBox b;
    b.engine->setRateLimit(M);
    QElapsedTimer t;
    t.start();
    const auto x = b.add(s.url("size=2097152&seed=1"));
    const auto y = b.add(s.url("size=2097152&seed=2"));
    QVERIFY(b.reaches(x, State::Finished));
    QVERIFY(b.reaches(y, State::Finished));
    const auto ms = t.elapsed();
    qInfo("4 MiB, 1 MiB/sn: %lld ms", ms);
    QVERIFY(ms > 3500 && ms < 5000);
    QVERIFY(b.content(x) == TestServer::body(2 * M, 1));
    QVERIFY(b.content(y) == TestServer::body(2 * M, 2));
  }
  void canBeLiftedWhileRunning() {
    TestServer s;
    EngineBox b;
    b.engine->setRateLimit(M / 2);
    const auto id = b.add(s.url("size=33554432"));
    QTest::qWait(1000);
    QVERIFY(b.info(id).downloaded < 2 * M);
    b.engine->setRateLimit(0);
    QVERIFY(b.reaches(id, State::Finished, 3000));
    QVERIFY(b.content(id) == TestServer::body(32 * M));
  }
  void pauseWorksWhileThrottled() {
    TestServer s;
    EngineBox b;
    b.engine->setRateLimit(100000);
    const auto id = b.add(s.url("size=33554432"));
    QTest::qWait(500);
    b.engine->pause(id);
    QVERIFY(b.reaches(id, State::Paused, 1000));
  }
};
QTEST_GUILESS_MAIN(TestRateLimit)
#include "test_rate_limit.moc"
