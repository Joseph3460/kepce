#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include "backend.h"
#include "phoneshare.h"
#include "server_fixture.h"

class FakePhone : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.kdeconnect.device.share")
 public:
  QStringList got;
 public slots:
  void shareUrl(const QString& url) { got << url; }
};
class FakeDaemon : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.kdeconnect.daemon")
 public slots:
  QMap<QString, QString> deviceNames(bool reachable, bool paired) {
    return reachable && paired ? QMap<QString, QString>{{"abc_1", "Deneme S1"}} : QMap<QString, QString>{};
  }
};

#ifdef _WIN32  // < ve > Windows'ta dosya adı olamaz
constexpr const char* kName = "Tatil & ş.mp4";
constexpr const char* kHtmlName = "Tatil &amp; ş.mp4";
#else
constexpr const char* kName = "Tatil & <ş>.mp4";
constexpr const char* kHtmlName = "Tatil &amp; &lt;ş&gt;.mp4";
#endif

class TestPhone : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<PhoneShare> share_;
  QByteArray data_;

  QString file(const QString& name = kName) {
    QFile f(tmp_->filePath(name));
    if (!f.open(QIODevice::WriteOnly)) qFatal("test dosyası yazılamadı");
    f.write(data_);
    return f.fileName();
  }
  QString start() { return share_->start(file(), QHostAddress::LocalHost); }
  // Ham istek: yanıtın tamamını döner.
  QByteArray get(const QString& path, const QByteArray& extra = {}, const char* method = "GET") {
    QTcpSocket s;
    s.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(QUrl(url_).port()));
    if (!s.waitForConnected(2000)) return "bağlanamadı";
    s.write(QByteArray(method) + " " + path.toUtf8() + " HTTP/1.1\r\nHost: x\r\n" + extra + "\r\n");
    QByteArray all;
    (void)QTest::qWaitFor([&] { all += s.readAll(); return s.state() == QAbstractSocket::UnconnectedState; }, 8000);
    return all + s.readAll();
  }
  static QByteArray body(const QByteArray& reply) { return reply.mid(reply.indexOf("\r\n\r\n") + 4); }
  QString url_, root_;

 private slots:
  void initTestCase() { qputenv("KEPCE_KDECONNECT", "yok.boyle.servis"); }
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    data_.resize(3'000'000);
    for (qsizetype i = 0; i < data_.size(); ++i) data_[i] = static_cast<char>((i * 7 + i / 251) & 0xff);
    share_ = std::make_unique<PhoneShare>();
    QCOMPARE(start(), QString());
    url_ = share_->url();
    root_ = QUrl(url_).path();
  }
  void cleanup() { share_.reset(); }

  void portIsOpenInFirewallRange() { QVERIFY(QUrl(url_).port() >= 1750 && QUrl(url_).port() <= 1764); }
  void showsPageThenFile() {
    const QByteArray page = get(root_);
    QVERIFY(page.startsWith("HTTP/1.1 200"));
    QVERIFY(page.contains(kHtmlName));
    QVERIFY(page.contains((root_ + "/dosya").toUtf8()));
    QCOMPARE(share_->status(), QString("waiting"));
    const QByteArray reply = get(root_ + "/dosya");
    QVERIFY(reply.contains("filename*=UTF-8''" + QUrl::toPercentEncoding(kName) + "\r\n"));
    QVERIFY(reply.contains("Content-Type: video/mp4"));
    QVERIFY(body(reply) == data_);
    QCOMPARE(share_->status(), QString("done"));
  }
  void onlyTheSecretAddressWorks() {
    for (const QString& path : {QString("/"), QString("/dosya"), QString("/00000000000000000000000000000000/dosya"), root_ + "/../../etc/passwd",
                                root_ + "/baska", root_.left(10)})
      QVERIFY2(get(path).startsWith("HTTP/1.1 404"), qPrintable(path));
    QVERIFY(get(root_ + "/dosya", {}, "POST").startsWith("HTTP/1.1 405"));
    QCOMPARE(share_->status(), QString("waiting"));
  }
  void addressChangesEveryTime() {
    QCOMPARE(start(), QString());
    QVERIFY(share_->url() != url_);
    QCOMPARE(QUrl(share_->url()).path().size(), 33);
    url_ = share_->url();
    QVERIFY(get(root_).startsWith("HTTP/1.1 404"));  // eskisi artık geçmez
  }
  void resumes() {
    const QByteArray reply = get(root_ + "/dosya", "Range: bytes=2999000-\r\n");
    QVERIFY(reply.startsWith("HTTP/1.1 206"));
    QVERIFY(reply.contains("Content-Range: bytes 2999000-2999999/3000000"));
    QVERIFY(body(reply) == data_.mid(2999000));
    QVERIFY(get(root_ + "/dosya", "Range: bytes=3000000-\r\n").startsWith("HTTP/1.1 416"));
  }
  void rangeForms() {
    const auto r = [](const char* h) { return PhoneShare::parseRange(h, 100); };
    QVERIFY(r("bytes=0-0").partial && r("bytes=0-0").to == 0);
    QVERIFY(r("bytes=-10").from == 90 && r("bytes=-500").from == 0);
    QVERIFY(r("bytes=90-500").to == 99);
    QVERIFY(!r("bytes=100-").valid && !r("bytes=-0").valid && !r("bytes=9-5").valid);
    for (const char* whole : {"", "bytes=a-b", "bytes=1-2,5-6", "satir=1-2"}) QVERIFY(!r(whole).partial && r(whole).to == 99);
    QVERIFY(!PhoneShare::parseRange("bytes=0-", 0).valid);
  }
  void headSendsNoBody() {
    const QByteArray reply = get(root_ + "/dosya", {}, "HEAD");
    QVERIFY(reply.contains("Content-Length: 3000000"));
    QCOMPARE(body(reply).size(), 0);
  }
  void emptyFile() {
    data_.clear();
    QCOMPARE(start(), QString());
    url_ = share_->url();
    const QByteArray reply = get(QUrl(url_).path() + "/dosya");
    QVERIFY(reply.startsWith("HTTP/1.1 200") && reply.contains("Content-Length: 0"));
  }
  void garbageIsHarmless() {
    QTcpSocket s;
    s.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(QUrl(url_).port()));
    QVERIFY(s.waitForConnected(2000));
    s.write(QByteArray(200000, 'x'));
    QTRY_COMPARE(s.state(), QAbstractSocket::UnconnectedState);
    QVERIFY(get("").startsWith("HTTP/1.1 404"));
    QVERIFY(get(root_).startsWith("HTTP/1.1 200"));
  }
  void closingStopsNewButFinishesCurrent() {
    data_ = QByteArray(40'000'000, 'k');
    QCOMPARE(start(), QString());
    url_ = share_->url();
    QTcpSocket s;
    s.setReadBufferSize(65536);
    s.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(QUrl(url_).port()));
    QVERIFY(s.waitForConnected(2000));
    s.write("GET " + QUrl(url_).path().toUtf8() + "/dosya HTTP/1.1\r\n\r\n");
    qint64 got = 0;
    QTRY_COMPARE(share_->status(), QString("sending"));
    share_->stop();
    QCOMPARE(share_->url(), QString());
    QVERIFY(QTest::qWaitFor([&] { got += s.readAll().size(); return s.state() == QAbstractSocket::UnconnectedState && s.bytesAvailable() == 0; }, 15000));
    QVERIFY(got > 40'000'000);
    QCOMPARE(share_->status(), QString());
    QCOMPARE(get(QUrl(url_).path()), QByteArray("bağlanamadı"));
  }
  void missingFileIsExplained() {
    QVERIFY(share_->start(tmp_->filePath("yok.mp4"), QHostAddress::LocalHost).contains("yerinde"));
    QCOMPARE(share_->url(), QString());
  }
  void sendsThroughKdeConnect() {
#ifdef _WIN32
    QSKIP("Windows'ta yalnızca QR var");
#endif
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) QSKIP("oturum veri yolu yok");
    FakePhone phone;
    FakeDaemon daemon;
    qDBusRegisterMetaType<QMap<QString, QString>>();
    const QString name = "io.github.joseph3460.KepceTest" + QString::number(QCoreApplication::applicationPid());
    auto other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "telefon");
    QVERIFY(other.registerService(name));
    QVERIFY(other.registerObject("/modules/kdeconnect", &daemon, QDBusConnection::ExportAllSlots));
    QVERIFY(other.registerObject("/modules/kdeconnect/devices/abc_1/share", &phone, QDBusConnection::ExportAllSlots));
    qputenv("KEPCE_KDECONNECT", name.toUtf8());
    QCOMPARE(start(), QString());
    QTRY_COMPARE(share_->devices().size(), 1);
    QCOMPARE(share_->devices()[0].toMap()["name"].toString(), QString("Deneme S1"));
    QSignalSpy result(share_.get(), &PhoneShare::handedOver);
    share_->sendTo("abc_1");
    QTRY_COMPARE(result.size(), 1);
    QCOMPARE(result[0][0].toString(), QString());
    QCOMPARE(phone.got.size(), 1);
    QCOMPARE(QUrl(phone.got[0]).toLocalFile(), tmp_->filePath(kName));
    for (const char* bad : {"../kotu", "yok"}) {
      result.clear();
      share_->sendTo(bad);
      QTRY_COMPARE(result.size(), 1);
      QVERIFY(!result[0][0].toString().isEmpty());
    }
    qputenv("KEPCE_KDECONNECT", "yok.boyle.servis");
  }
};
QTEST_GUILESS_MAIN(TestPhone)
#include "test_phone.moc"
