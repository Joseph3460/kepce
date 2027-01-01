#include <QFileInfo>
#include <QSettings>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "browsers.h"
#include "ipc.h"
#include "server_fixture.h"

// Köprü programını gerçek bir tarayıcı gibi konuşturur.
class TestIpc : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<TestServer> server_;
  std::unique_ptr<Backend> b_;
  std::unique_ptr<Ipc> ipc_;
  std::unique_ptr<QProcess> host_;

  std::string url(const char* q) const { return server_->url(q); }
  QJsonObject ask(QJsonObject m, int timeout = 12000) {
    const QByteArray data = QJsonDocument(m).toJson(QJsonDocument::Compact);
    const auto size = static_cast<uint32_t>(data.size());
    host_->write(reinterpret_cast<const char*>(&size), 4);
    host_->write(data);
    QByteArray in;
    const auto complete = [&] {
      in += host_->readAllStandardOutput();
      return in.size() >= 4 && in.size() >= 4 + *reinterpret_cast<const uint32_t*>(in.constData());
    };
    return QTest::qWaitFor(complete, timeout) ? QJsonDocument::fromJson(in.mid(4)).object() : QJsonObject();
  }
  QJsonObject download(const char* query, QJsonObject extra = {}) {
    extra["type"] = "download";
    extra["url"] = QString::fromStdString(url(query));
    return ask(extra);
  }
  int rows() const { return b_->downloads()->rowCount(); }

 private slots:
  // Ortak klasördeki (ör. /tmp) kapıyı başka bir kullanıcı önceden açıp çerezleri alabilirdi.
  void socketIsInPrivateFolder() {
#ifdef _WIN32
    QSKIP("Windows'ta adlandırılmış kanal kullanılır.");
#endif
    const QByteArray saved = qgetenv("KEPCE_SOCKET");
    qunsetenv("KEPCE_SOCKET");
    const QFileInfo socket(Ipc::defaultName());
    if (!saved.isEmpty()) qputenv("KEPCE_SOCKET", saved);
    QVERIFY2(socket.isAbsolute(), qPrintable(socket.filePath()));
    const QFileInfo folder(socket.path());
    QVERIFY(folder.isDir() && folder.isWritable());
    QVERIFY(!(folder.permissions() & (QFile::WriteGroup | QFile::WriteOther)));
  }
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    b_ = std::make_unique<Backend>(tmp_->filePath("k.db"), tmp_->filePath("k.conf"));
    b_->setDownloadFolder(tmp_->filePath("in"));
    ipc_ = std::make_unique<Ipc>(*b_);
    const QString name = tmp_->filePath("soket");
    QVERIFY(ipc_->listen(name));
    host_ = std::make_unique<QProcess>();
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("KEPCE_SOCKET", name);
    host_->setProcessEnvironment(env);
    host_->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    host_->start(KEPCE_HOST);
    QVERIFY(host_->waitForStarted());
  }
  void cleanup() {
    host_->closeWriteChannel();
    QVERIFY(host_->waitForFinished(3000));  // tarayıcı kapanınca köprü de kapanmalı
    ipc_.reset();
    b_.reset();
  }

  void acceptsDownload() {
    const QJsonObject r = download("size=1000&type=application/pdf&cd=attachment;%20filename=a.pdf",
                                   {{"cookie", "oturum=1"}, {"referer", "https://site.test/x"}, {"userAgent", "Zen"},
                                    {"mime", "application/pdf"}, {"size", 1000}, {"ref", 42}});
    QCOMPARE(r["ok"].toBool(), true);
    QCOMPARE(r["ref"].toInt(), 42);
    QVERIFY(r["id"].toInt() > 0);
    QTRY_VERIFY(QFile::exists(tmp_->filePath("in/Belge/a.pdf")));
    const auto headers = server_->log()[0]["headers"];
    QCOMPARE(headers["cookie"].toString(), "oturum=1");
    QCOMPARE(headers["referer"].toString(), "https://site.test/x");
    QCOMPARE(headers["user-agent"].toString(), "Zen");
  }
  void refusalLeavesNoTrace_data() {
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<QJsonObject>("extra");
    QTest::newRow("404") << QByteArray("status=404") << QJsonObject();
    QTest::newRow("giriş sayfası") << QByteArray("size=500&type=text/html") << QJsonObject{{"mime", "application/zip"}};
    QTest::newRow("başka boyut") << QByteArray("size=500") << QJsonObject{{"size", 900}};
  }
  void refusalLeavesNoTrace() {
    QFETCH(QByteArray, query);
    QFETCH(QJsonObject, extra);
    QSignalSpy failed(b_.get(), &Backend::downloadFailed);
    const QJsonObject r = download(query, extra);
    QCOMPARE(r["ok"].toBool(true), false);
    QVERIFY(!r["error"].toString().isEmpty());
    QTest::qWait(300);
    QCOMPARE(rows(), 0);
    QCOMPARE(failed.size(), 0);
    int files = 0;
    QDirIterator it(tmp_->filePath("in"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) it.next(), ++files;
    QCOMPARE(files, 0);
  }
  void silentServerIsRefusedInTime() {
    QElapsedTimer t;
    t.start();
    const QJsonObject r = ask({{"type", "download"}, {"url", "http://127.0.0.1:1/x"}}, 13000);
    QCOMPARE(r["ok"].toBool(true), false);
    QVERIFY(t.elapsed() < 12000);
    QCOMPARE(rows(), 0);
  }
  void fullQueueStillAnswers() {
    b_->setMaxActive(1);
    QCOMPARE(download("size=8388608&rate=100000")["ok"].toBool(), true);
    QCOMPARE(download("size=8388608&rate=100000&x=1")["ok"].toBool(), true);
    QTRY_COMPARE(b_->counts()["active"].toInt(), 1);
    QCOMPARE(b_->counts()["waiting"].toInt(), 1);
  }
  void sameLinkTwice() {
    const auto first = download("size=8388608&rate=100000");
    const auto second = download("size=8388608&rate=100000");
    QCOMPARE(second["ok"].toBool(), true);
    QCOMPARE(second["id"], first["id"]);
    QCOMPARE(rows(), 1);
  }
  void discard() {
    const auto r = download("size=8388608&rate=100000");
    QCOMPARE(ask({{"type", "discard"}, {"id", r["id"]}})["ok"].toBool(), true);
    QTRY_COMPARE(rows(), 0);
  }
  void rejectsUnknownAndUnsafe() {
    QCOMPARE(ask({{"type", "show"}})["ok"].toBool(true), false);
    QCOMPARE(ask({{"type", "download"}, {"url", "file:///etc/passwd"}})["ok"].toBool(true), false);
    QCOMPARE(ask({{"type", "ping"}})["ok"].toBool(), true);
  }
  void registersOnlyWithInstalledBrowsers() {
#ifdef _WIN32
    const QString key = "HKEY_CURRENT_USER\\Software\\Mozilla\\NativeMessagingHosts\\io.github.joseph3460.kepce";
    if (!qEnvironmentVariableIsSet("CI")) QSKIP("gerçek kayıt defterini değiştirir");
    QCOMPARE(registerWithBrowsers(tmp_->filePath("t"), "C:/yok/kepce-host.exe").size(), 0);
    QCOMPARE(registerWithBrowsers(tmp_->filePath("t"), KEPCE_HOST).size(), 2);
    QFile m(QSettings(key, QSettings::NativeFormat).value(".").toString());
    QVERIFY(m.open(QIODevice::ReadOnly));
    QCOMPARE(QDir::fromNativeSeparators(QJsonDocument::fromJson(m.readAll())["path"].toString()), KEPCE_HOST);
    return;
#endif
    const QString home = tmp_->path();
    QDir().mkpath(home + "/.mozilla");
    QDir().mkpath(home + "/.config/google-chrome");
    QCOMPARE(registerWithBrowsers(home, "/yok/kepce-host").size(), 0);
    const QStringList written = registerWithBrowsers(home, KEPCE_HOST);
    QCOMPARE(written.size(), 2);
    QFile f(home + "/.config/google-chrome/NativeMessagingHosts/io.github.joseph3460.kepce.json");
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(QJsonDocument::fromJson(f.readAll())["path"].toString(), KEPCE_HOST);
    QVERIFY(!QDir(home + "/.config/chromium").exists());
    QCOMPARE(registerWithBrowsers(home, KEPCE_HOST).size(), 0);  // değişmediyse yazmaz
  }
  void secondCopyShowsWindow() {
    QSignalSpy shown(ipc_.get(), &Ipc::showRequested);
    QLocalSocket s;
    s.connectToServer(tmp_->filePath("soket"));
    s.write("{\"type\":\"show\",\"token\":\"t\",\"urls\":[\"https://a/b\"]}\nçöp\n");
    QTRY_COMPARE(shown.size(), 1);
    QCOMPARE(shown[0][1].toStringList(), QStringList{"https://a/b"});
    QTRY_VERIFY(s.bytesAvailable() > 20);
  }
};
QTEST_MAIN(TestIpc)
#include "test_ipc.moc"
