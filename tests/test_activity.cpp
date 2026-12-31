#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "activity.h"
#include "backend.h"
#include "server_fixture.h"

class TestActivity : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<TestServer> server_;
  std::unique_ptr<Backend> b_;

  QString url(const char* q) const { return QString::fromStdString(server_->url(q)); }
  static constexpr qint64 kMB = 1048576;

 private slots:
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    b_ = std::make_unique<Backend>(tmp_->filePath("k.db"), tmp_->filePath("k.conf"));
    b_->setDownloadFolder(tmp_->filePath("in"));
    b_->stopWatchingActivity();  // bu bilgisayarda oyun açık olsa da test aynı sonucu versin
  }
  void cleanup() { b_.reset(); }

  void recognisesGames() {
    QVERIFY(ActivityWatcher::isGame({"/home/a/.steam/ubuntu12_32/reaper", "SteamLaunch", "AppId=108600", "--", "x"}));
    QVERIFY(ActivityWatcher::isGame({"/usr/bin/python3", "/usr/share/lutris/bin/lutris-wrapper", "Oyun"}));
    QVERIFY(ActivityWatcher::isGame({"/usr/lib/jvm/bin/java", "-Xmx4G", "net.minecraft.client.main.Main"}));
  }
  void ignoresTools() {
    QVERIFY(!ActivityWatcher::isGame({"/home/a/.steam/ubuntu12_32/reaper", "SteamLaunch", "AppId=404790", "--", "godot"}));
    QVERIFY(!ActivityWatcher::isGame({"/home/a/.steam/ubuntu12_32/steam", "-silent"}));
    QVERIFY(!ActivityWatcher::isGame({"gamescope", "-W", "1280", "--", "bash", "-c", "deneme"}));
    QVERIFY(!ActivityWatcher::isGame({"/usr/bin/grep", "-r", "SteamLaunch"}));
    QVERIFY(!ActivityWatcher::isGame({"/usr/bin/java", "-jar", "sunucu.jar"}));
    QVERIFY(!ActivityWatcher::isGame({}));
  }
  void recognisesMicrophoneUse() {
    const QByteArray mic = R"({"corked":false,"resample_method":"PipeWire","properties":{"application.name":"Zen"}})";
    const QByteArray screen = R"({"corked":false,"properties":{"stream.capture.sink":"true"}})";
    const QByteArray paused = R"({"corked":true,"properties":{}})";
    const QByteArray meter = R"({"corked":false,"properties":{"media.name":"Peak detect"}})";
    QVERIFY(ActivityWatcher::usesMicrophone("[" + mic + "]"));
    QVERIFY(ActivityWatcher::usesMicrophone("[" + screen + "," + mic + "]"));
    QVERIFY(!ActivityWatcher::usesMicrophone("[" + screen + "," + paused + "," + meter + "]"));
    QVERIFY(!ActivityWatcher::usesMicrophone("[]"));
    QVERIFY(!ActivityWatcher::usesMicrophone("bozuk"));
  }
  void slowsDownAndRecovers() {
    QCOMPARE(b_->effectiveRateLimit(), 0);
    b_->setActivity(ActivityWatcher::Game);
    QCOMPARE(b_->effectiveRateLimit(), kMB);
    QCOMPARE(b_->slowReason(), QString("Oyun açık"));
    b_->setActivity(ActivityWatcher::Call);
    QCOMPARE(b_->slowReason(), QString("Görüşme sürüyor"));
    b_->setActivity(ActivityWatcher::None);
    QCOMPARE(b_->effectiveRateLimit(), kMB);  // kısa kesintide hız gidip gelmesin
    b_->setActivity(ActivityWatcher::None);
    b_->setActivity(ActivityWatcher::None);
    QCOMPARE(b_->effectiveRateLimit(), 0);
    QCOMPARE(b_->slowReason(), QString());
  }
  void shortGapDoesNotEndIt() {
    b_->setActivity(ActivityWatcher::Call);
    b_->setActivity(ActivityWatcher::None);
    b_->setActivity(ActivityWatcher::None);
    b_->setActivity(ActivityWatcher::Call);
    b_->setActivity(ActivityWatcher::None);
    b_->setActivity(ActivityWatcher::None);
    QCOMPARE(b_->effectiveRateLimit(), kMB);
  }
  void lowerUserLimitWins() {
    b_->setRateLimit(kMB / 2);
    b_->setActivity(ActivityWatcher::Game);
    QCOMPARE(b_->effectiveRateLimit(), kMB / 2);
    QCOMPARE(b_->slowReason(), QString());  // yavaşlatmadıysak öyle demeyelim
    QCOMPARE(b_->rateLimit(), kMB / 2);
  }
  void userCanOverrideUntilItEnds() {
    b_->setActivity(ActivityWatcher::Game);
    b_->ignoreActivity();
    QCOMPARE(b_->effectiveRateLimit(), 0);
    b_->setActivity(ActivityWatcher::Game);
    QCOMPARE(b_->effectiveRateLimit(), 0);
    for (int i = 0; i < 3; ++i) b_->setActivity(ActivityWatcher::None);
    b_->setActivity(ActivityWatcher::Game);
    QCOMPARE(b_->effectiveRateLimit(), kMB);
  }
  void settingsApply() {
    b_->setActivity(ActivityWatcher::Game);
    b_->setSlowLimit(2 * kMB);
    QCOMPARE(b_->effectiveRateLimit(), 2 * kMB);
    b_->setSmartSpeed(false);
    QCOMPARE(b_->effectiveRateLimit(), 0);
    QCOMPARE(b_->slowReason(), QString());
  }
  void realDownloadReallySlows() {
    b_->setSlowLimit(kMB / 2);
    b_->setActivity(ActivityWatcher::Call);
    b_->add(url("size=1572864"));  // 1,5 MB; 0,5 MB/sn ile ~3 sn
    QElapsedTimer t;
    t.start();
    QTRY_COMPARE_WITH_TIMEOUT(b_->counts()["done"].toInt(), 1, 15000);
    QVERIFY2(t.elapsed() > 1500, qPrintable(QString::number(t.elapsed())));
  }
  void watcherReports() {
    ActivityWatcher w;
    QSignalSpy spy(&w, &ActivityWatcher::checked);
    w.setActive(true);
    QTRY_VERIFY(spy.size() >= 1);
    w.setActive(false);
    const auto n = spy.size();
    QTest::qWait(300);
    QCOMPARE(spy.size(), n);
  }
};
QTEST_MAIN(TestActivity)
#include "test_activity.moc"
