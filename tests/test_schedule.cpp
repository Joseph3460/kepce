#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "backend.h"
#include "server_fixture.h"

// Not: ASCII dışı metinler QString(...) ile karşılaştırılır; Qt 6.12.1'de QString == "ş…" farklı metinlere eşit diyebiliyor.
class TestSchedule : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<TestServer> server_;
  std::unique_ptr<Backend> b_;
  QDateTime now_;

  void open() {
    b_ = std::make_unique<Backend>(tmp_->filePath("k.db"), tmp_->filePath("k.conf"), nullptr, [this] { return now_; });
    b_->setDownloadFolder(tmp_->filePath("in"));
  }
  QString url(const char* q) const { return QString::fromStdString(server_->url(q)); }
  QVariant row(int r, int role) const { return b_->downloads()->index(r, 0).data(role); }
  QString state(int r = 0) const { return row(r, DownloadModel::StateRole).toString(); }
  QString detail(int r = 0) const { return row(r, DownloadModel::DetailRole).toString(); }
  qint64 id(int r = 0) const { return row(r, DownloadModel::IdRole).toLongLong(); }
  void at(const char* time, int days = 0) {
    now_ = QDateTime(QDate(2026, 12, 31).addDays(days), QTime::fromString(time, "HH:mm"));
    b_->checkSchedule();
  }

 private slots:
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    now_ = QDateTime(QDate(2026, 12, 31), QTime(20, 0));
    qputenv("KEPCE_YTDLP", TEST_DIR "/fake_ytdlp.py");
    qputenv("FAKE_LOG", tmp_->filePath("log").toUtf8());
    open();
  }
  void cleanup() { b_.reset(); }

  void windowArithmetic_data() {
    QTest::addColumn<QTime>("now");
    QTest::addColumn<QTime>("start");
    QTest::addColumn<QTime>("end");
    QTest::addColumn<bool>("inside");
    QTest::newRow("gündüz içinde") << QTime(12, 0) << QTime(9, 0) << QTime(17, 0) << true;
    QTest::newRow("başlangıç anı") << QTime(9, 0) << QTime(9, 0) << QTime(17, 0) << true;
    QTest::newRow("bitiş anı") << QTime(17, 0) << QTime(9, 0) << QTime(17, 0) << false;
    QTest::newRow("gece yarısını aşan, önce") << QTime(23, 30) << QTime(23, 0) << QTime(7, 0) << true;
    QTest::newRow("gece yarısını aşan, sonra") << QTime(3, 0) << QTime(23, 0) << QTime(7, 0) << true;
    QTest::newRow("gece yarısını aşan, dışında") << QTime(12, 0) << QTime(23, 0) << QTime(7, 0) << false;
    QTest::newRow("aynı saat: tüm gün") << QTime(12, 0) << QTime(5, 0) << QTime(5, 0) << true;
  }
  void windowArithmetic() {
    QFETCH(QTime, now);
    QFETCH(QTime, start);
    QFETCH(QTime, end);
    QTEST(Backend::insideWindow(now, start, end), "inside");
  }
  void startsAtGivenTime() {
    QCOMPARE(b_->add(url("size=10"), {}, {}, "23:00"), QString());
    QTRY_COMPARE(state(), "scheduled");
    QCOMPARE(detail(), QString("Bugün 23:00'te başlayacak"));
    QCOMPARE(b_->counts()["waiting"].toInt(), 1);
    at("22:59");
    QTest::qWait(200);
    QCOMPARE(state(), "scheduled");
    QCOMPARE(server_->log().size(), 0);
    at("23:00");
    QTRY_COMPARE(state(), "done");
  }
  void pastTimeMeansTomorrow() {
    b_->add(url("size=10"), {}, {}, "07:30");
    QTRY_COMPARE(detail(), QString("Yarın 07:30'da başlayacak"));
    at("23:59");
    QCOMPARE(state(), "scheduled");
    at("07:31", 1);
    QTRY_COMPARE(state(), "done");
  }
  void suffixFollowsReading() {
    QCOMPARE(Backend::timeWithSuffix(QTime(9, 0)), "09:00'da");
    QCOMPARE(Backend::timeWithSuffix(QTime(3, 0)), "03:00'te");
    QCOMPARE(Backend::timeWithSuffix(QTime(5, 0)), "05:00'te");
    QCOMPARE(Backend::timeWithSuffix(QTime(8, 0)), "08:00'de");
    QCOMPARE(Backend::timeWithSuffix(QTime(0, 0)), "00:00'da");
    QCOMPARE(Backend::timeWithSuffix(QTime(20, 0)), "20:00'de");
    QCOMPARE(Backend::timeWithSuffix(QTime(8, 15)), "08:15'te");
    QCOMPARE(Backend::timeWithSuffix(QTime(8, 40)), "08:40'ta");
  }
  void scheduleSurvivesRestartAndMissedTime() {
    b_->add(url("size=10"), {}, {}, "23:00");
    QTRY_COMPARE(state(), "scheduled");
    b_.reset();
    open();
    QCOMPARE(state(), "scheduled");
    QVERIFY(detail().contains("23:00"));
    b_.reset();
    now_ = now_.addDays(2);  // o saatte Kepçe kapalıydı
    open();
    QTRY_COMPARE(state(), "done");
  }
  void userCanStartOrCancelEarly() {
    b_->add(url("size=10"), {}, {}, "23:00");
    b_->add(url("size=10&x=1"), {}, {}, "23:00");
    QTRY_COMPARE(state(1), "scheduled");
    b_->resume(id(1));
    QTRY_COMPARE(state(1), "done");
    b_->pause(id(0));
    QTRY_COMPARE(state(0), "paused");
    at("23:30");
    QTest::qWait(200);
    QCOMPARE(state(0), "paused");  // iptal edilen zaman geri gelmez
  }
  void scheduleExistingDownload() {
    b_->add(url("size=8388608&rate=300000"));
    QTRY_COMPARE(state(), "active");
    QCOMPARE(b_->schedule(id(), "21:15"), QString());
    QTRY_COMPARE(state(), "scheduled");
    server_->set("rate=0");
    at("21:15");
    QTRY_COMPARE(state(), "done");
    QVERIFY(!b_->schedule(id(), "21:15").isEmpty());  // bitmiş dosya zamanlanamaz
    QVERIFY(!b_->schedule(id(), "25:99").isEmpty());
  }
  void videoAtGivenTime() {
    b_->addVideo("https://video.test/1", "", "best", "23:00");
    QCOMPARE(state(), "scheduled");
    at("23:00");
    QTRY_COMPARE(state(), "done");
  }

  void windowHoldsAndReleases() {
    b_->setWindow(true, "02:00", "07:00");
    QCOMPARE(b_->windowText(), QString("02:00–07:00"));
    b_->add(url("size=8388608&rate=300000"), {}, {}, "window");
    b_->addVideo("https://video.test/yavas", "", "best", "window");
    QTRY_COMPARE(state(1), "scheduled");
    QCOMPARE(state(0), "scheduled");
    QCOMPARE(detail(1), QString("02:00'de başlayacak (indirme saatleri)"));
    at("02:00", 1);
    QTRY_COMPARE(state(1), "active");
    QTRY_COMPARE(state(0), "active");
    at("07:00", 1);
    QTRY_COMPARE(state(1), "scheduled");
    QTRY_COMPARE(state(0), "scheduled");
    server_->set("rate=0");
    at("02:00", 2);
    QTRY_COMPARE(state(1), "done");
    QTRY_COMPARE_WITH_TIMEOUT(state(0), "done", 9000);
  }
  void enablingWindowPausesRunning() {
    b_->add(url("size=8388608&rate=300000"));
    b_->add(url("size=10"), {}, {}, "later");
    QTRY_COMPARE(state(1), "active");
    b_->setWindow(true, "02:00", "07:00");
    QTRY_COMPARE(state(1), "scheduled");
    b_->setWindow(false, "02:00", "07:00");
    QTRY_COMPARE(state(1), "active");
    QCOMPARE(state(0), "paused");  // elle duraklatılana dokunulmaz
  }
  void explicitStartIgnoresWindow() {
    b_->setWindow(true, "02:00", "07:00");
    b_->add(url("size=8388608&rate=300000"), {}, {}, "now");
    QTRY_COMPARE(state(), "active");
    at("20:05");
    QTest::qWait(200);
    QCOMPARE(state(), "active");
  }
  void browserDownloadWaitsForWindow() {
    b_->setWindow(true, "02:00", "07:00");
    BrowserDownload d;
    d.url = url("size=8388608&rate=300000");
    qint64 accepted = 0;
    b_->addFromBrowser(d, [&](qint64 i, const QString&) { accepted = i; });
    QTRY_VERIFY(accepted > 0);  // bağlantı doğrulanır, sonra saatini bekler
    QTRY_COMPARE(state(), "scheduled");
    at("02:30", 1);
    QTRY_COMPARE(state(), "active");
  }
  void restartOutsideWindowStaysHeld() {
    b_->setWindow(true, "19:00", "21:00");
    b_->add(url("size=8388608&rate=300000"), {}, {}, "window");
    QTRY_COMPARE(state(), "active");
    b_.reset();
    now_ = now_.addSecs(3 * 3600);
    const auto before = server_->log().size();
    for (int i = 0; i < 15; ++i) {  // başlangıç sırası zamana bağlı olmasın
      open();
      QTest::qWait(20);
      b_.reset();
    }
    open();
    QTRY_COMPARE(state(), "scheduled");
    QTest::qWait(200);
    QCOMPARE(server_->log().size(), before);
  }
  void waitingDownloadsNeverTouchTheNetwork() {
    b_->setWindow(true, "02:00", "07:00");
    for (int i = 0; i < 20; ++i)
      for (const char* when : {"later", "window", "23:00"})
        QCOMPARE(b_->add(url(qPrintable(QString("size=10&n=%1%2").arg(i).arg(when[0]))), {}, {}, when), QString());
    QTest::qWait(500);
    QCOMPARE(server_->log().size(), 0);
    QCOMPARE(b_->counts()["waiting"].toInt(), 60);
  }
  void nextTimeHint() {
    QCOMPARE(b_->nextTimeText("23:00"), QString("Bugün 23:00'te başlar"));
    QCOMPARE(b_->nextTimeText("08:00"), QString("Yarın 08:00'de başlar"));
    QCOMPARE(b_->nextTimeText("bozuk"), QString());
  }
};
QTEST_MAIN(TestSchedule)
#include "test_schedule.moc"
