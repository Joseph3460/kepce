#include <QCryptographicHash>
#include <QDBusError>
#include <QDBusMessage>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "backend.h"
#include "server_fixture.h"

// İndirme bittikten sonrası: dosya denetimi ve bilgisayarı kapatma.
class TestFinish : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<TestServer> server_;
  std::unique_ptr<Backend> b_;
  int poweredOff_ = 0;

  QString url(const char* q) const { return QString::fromStdString(server_->url(q)); }
  qint64 id(int r = 0) const { return b_->downloads()->index(r, 0).data(DownloadModel::IdRole).toLongLong(); }
  QString path(const QString& name) const { return tmp_->filePath(name); }
  bool run(const char* exe, const QStringList& args) {
    QProcess p;
    p.setWorkingDirectory(tmp_->path());
    p.start(exe, args);
    return p.waitForFinished(20000) && p.exitCode() == 0;
  }
  void damage(const QString& name) {
    QFile f(path(name));
    QVERIFY(f.open(QIODevice::ReadWrite));
    f.seek(f.size() / 2);
    f.write(QByteArray(2000, 'x'));
  }
  QString check(const QString& name) {
    FileChecker c;
    if (!c.start(path(name)).isEmpty()) return "açılmadı";
    return QTest::qWaitFor([&] { return !c.running(); }, 20000) ? c.verdict() : QString("bitmedi");
  }

 private slots:
  void init() {
    qputenv("KEPCE_TEST", "1");
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    b_ = std::make_unique<Backend>(path("k.db"), path("k.conf"));
    b_->setDownloadFolder(path("in"));
    poweredOff_ = 0;
    b_->setPowerOff([this] { ++poweredOff_; });
    QFile f(path("veri"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray data;
    for (int i = 0; data.size() < 300000; ++i) data += QCryptographicHash::hash(QByteArray::number(i), QCryptographicHash::Sha256);
    f.write(data);
  }
  void cleanup() { b_.reset(); }

  void findsDamagedArchives() {
    QVERIFY(run("bsdtar", {"-a", "-cf", "a.zip", "veri"}) && run("bsdtar", {"-czf", "a.tar.gz", "veri"}) && run("bsdtar", {"-cJf", "a.tar.xz", "veri"}));
    for (const char* name : {"a.zip", "a.tar.gz", "a.tar.xz"}) {
      QCOMPARE(check(name), QString("ok"));
      damage(name);
      QCOMPARE(check(name), QString("bad"));
    }
  }
  void findsDamagedMedia() {
    QVERIFY(run("ffmpeg", {"-loglevel", "error", "-f", "lavfi", "-i", "testsrc=duration=4:size=320x240", "-f", "lavfi", "-i", "sine=duration=4", "a.mp4"}));
    QVERIFY(run("ffmpeg", {"-loglevel", "error", "-i", "a.mp4", "a.mp3"}));
    QCOMPARE(check("a.mp4"), QString("ok"));
    QCOMPARE(check("a.mp3"), QString("ok"));
    QVERIFY(QFile::copy(path("a.mp4"), path("yarim.mp4")) && QFile::resize(path("yarim.mp4"), QFileInfo(path("a.mp4")).size() / 2));
    QCOMPARE(check("yarim.mp4"), QString("bad"));
    damage("a.mp4");
    QCOMPARE(check("a.mp4"), QString("maybe"));
  }
  void otherTypesNeedACode() {
    QCOMPARE(check("veri"), QString("unknown"));
    FileChecker c;
    QCOMPARE(c.start(path("veri")), QString());
    QTRY_VERIFY(!c.running());
    QFile f(path("veri"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray data = f.readAll();
    using H = QCryptographicHash;
    for (const H::Algorithm a : {H::Md5, H::Sha1, H::Sha256, H::Sha512}) {
      const QString hex = QString::fromLatin1(H::hash(data, a).toHex());
      QCOMPARE(c.compare("SHA: " + hex.toUpper() + "  dosya.iso"), QString("match"));
      QCOMPARE(c.compare(QString(hex.size(), '0')), QString("different"));
    }
    QCOMPARE(c.compare("abc"), QString("invalid"));
    QCOMPARE(c.compare(" "), QString());
  }
  void missingFileIsExplained() {
    FileChecker c;
    QVERIFY(c.start(path("yok")).contains("yerinde"));
    QVERIFY(!c.running());
  }
  void stoppingIsImmediate() {
    QFile f(path("buyuk"));
    QVERIFY(f.open(QIODevice::WriteOnly) && f.resize(3LL << 30));  // seyrek dosya
    f.close();
    FileChecker c;
    c.start(path("buyuk"));
    QElapsedTimer t;
    t.start();
    c.stop();
    QVERIFY(t.elapsed() < 1000 && !c.running());
    QCOMPARE(c.start(path("veri")), QString());  // eskisinin sonucu yenisine karışmaz
    QTRY_VERIFY(!c.running());
    QCOMPARE(c.compare(QString::fromLatin1(QCryptographicHash::hash([&] { QFile v(path("veri")); (void)v.open(QIODevice::ReadOnly); return v.readAll(); }(), QCryptographicHash::Sha256).toHex())), QString("match"));
  }

  void powersOffAfterLastDownload() {
    b_->add(url("size=2000000&rate=1000000"));
    b_->add(url("size=3000000&rate=1000000"));
    b_->setShutdownWhenDone(true);
    QVERIFY(b_->shutdownWhenDone());
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    QTRY_VERIFY(b_->shutdownIn() > 0);
    QCOMPARE(poweredOff_, 0);
    for (int i = 0; i < Backend::kShutdownDelay; ++i) b_->shutdownTick();
    QCOMPARE(poweredOff_, 1);
    QVERIFY(!b_->shutdownWhenDone());
  }
  void canBeCancelledDuringCountdown() {
    b_->add(url("size=500000&rate=500000"));
    b_->setShutdownWhenDone(true);
    QTRY_VERIFY(b_->shutdownIn() > 0);
    b_->setShutdownWhenDone(false);
    for (int i = 0; i < 100; ++i) b_->shutdownTick();
    QCOMPARE(poweredOff_, 0);
    QCOMPARE(b_->shutdownIn(), 0);
  }
  void newDownloadPostponesIt() {
    b_->add(url("size=500000&rate=500000"));
    b_->setShutdownWhenDone(true);
    QTRY_VERIFY(b_->shutdownIn() > 0);
    b_->add(url("size=1500000&rate=500000&n=2"));
    b_->shutdownTick();
    QCOMPARE(b_->shutdownIn(), 0);
    QVERIFY(b_->shutdownWhenDone());
    QTRY_VERIFY_WITH_TIMEOUT(b_->shutdownIn() > 0, 10000);
    QCOMPARE(poweredOff_, 0);
  }
  void pausingDoesNotPowerOff() {
    b_->add(url("size=8388608&rate=300000"));
    b_->setShutdownWhenDone(true);
    QTRY_COMPARE(b_->counts()["active"].toInt(), 1);
    b_->pauseAll();
    QTest::qWait(500);
    QCOMPARE(b_->shutdownIn(), 0);
  }
  void waitsForScheduledOnes() {
    b_->add(url("size=10"));
    b_->add(url("size=10&n=2"), {}, {}, QTime::currentTime().addSecs(7200).toString("HH:mm"));
    b_->setShutdownWhenDone(true);
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    QTest::qWait(300);
    QCOMPARE(b_->shutdownIn(), 0);
  }
  void slowDesktopIsNotForcedOff() {
    const auto error = [](QDBusError::ErrorType t) { return QDBusMessage::createError(t, "deneme"); };
    QVERIFY(Backend::needsDirectPowerOff(error(QDBusError::ServiceUnknown)));  // KDE yok
    QVERIFY(!Backend::needsDirectPowerOff(error(QDBusError::NoReply)));        // yanıt gecikti
    QVERIFY(!Backend::needsDirectPowerOff(QDBusMessage::createMethodCall("a.b", "/", "a.b", "c").createReply()));
  }
  void nothingToWaitFor() {
    b_->setShutdownWhenDone(true);
    QVERIFY(!b_->shutdownWhenDone());
  }
};
QTEST_MAIN(TestFinish)
#include "test_finish.moc"
