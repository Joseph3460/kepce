#include <QCryptographicHash>
#include <QTemporaryDir>
#include <QTest>
#include <future>

#include "backend.h"
#include "server_fixture.h"

class TestWatch : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<TestServer> server_;
  std::unique_ptr<Backend> b_;

  QString path(const QString& name) const { return tmp_->filePath(name); }
  QString url(const std::string& q) const { return QString::fromStdString(server_->url(q)); }
  QVariant row(int role) const { return b_->downloads()->index(0, 0).data(role); }
  qint64 id() const { return row(DownloadModel::IdRole).toLongLong(); }
  QString state() const { return row(DownloadModel::StateRole).toString(); }
  bool ready() { return QTest::qWaitFor([&] { return row(DownloadModel::WatchableRole).toBool(); }, 8000); }
  // Oynatıcıya verilen adres
  std::string watch() {
    QFile::remove(path("adres"));
    if (!b_->watch(id()).isEmpty()) return {};
    QFile f(path("adres"));
    if (!QTest::qWaitFor([&] { return f.exists() && f.size() > 0; }, 5000) || !f.open(QIODevice::ReadOnly)) return {};
    return f.readAll().trimmed().toStdString();
  }
  static bool finished(const std::future<HttpReply>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
  HttpReply get(const std::string& address, const std::vector<std::string>& headers = {}) {
    auto f = std::async(std::launch::async, [=] { return httpGet(address, headers); });
    return QTest::qWaitFor([&] { return finished(f); }, 25000) ? f.get() : HttpReply{};
  }
  int run(const QString& exe, const QStringList& args, QByteArray* out = nullptr) {
    QProcess p;
    p.start(exe, args);
    if (!QTest::qWaitFor([&] { return p.state() == QProcess::NotRunning; }, 25000)) return -1;
    if (out) *out = p.readAllStandardOutput();
    return p.exitCode();
  }

 private slots:
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    QFile player(path("oynatici"));
    QVERIFY(player.open(QIODevice::WriteOnly));
    player.write("#!/bin/sh\nprintf '%s' \"$1\" > '" + path("gecici").toUtf8() + "' && mv '" + path("gecici").toUtf8() + "' '" + path("adres").toUtf8() + "'\n");
    player.close();
    player.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("KEPCE_PLAYER", path("oynatici").toUtf8());
    qputenv("KEPCE_YTDLP", TEST_DIR "/fake_ytdlp.py");
    qputenv("FAKE_LOG", path("log").toUtf8());
    b_ = std::make_unique<Backend>(path("k.db"), path("k.conf"));
    b_->setDownloadFolder(path("in"));
  }
  void cleanup() { b_.reset(); }

  void requestedPlaceComesFirst() {
    const int64_t size = 60 << 20;
    b_->add(url("size=" + std::to_string(size) + "&rate=1500000"), "film.mp4");
    QVERIFY(ready());
    const std::string address = watch();
    QVERIFY(address.starts_with("http://127.0.0.1:") && address.ends_with("/film.mp4"));
    const HttpReply tail = get(address, {"Range: bytes=50000000-50199999"});
    QCOMPARE(tail.status, 206L);
    QCOMPARE(tail.headers.at("content-range"), "bytes 50000000-50199999/" + std::to_string(size));
    QVERIFY(tail.body == TestServer::body(50200000).mid(50000000));
    const HttpReply start = get(address, {"Range: bytes=0-999999"});
    QVERIFY(start.body == TestServer::body(1000000));
    QCOMPARE(state(), QString("active"));  // ikisi de indirme bitmeden geldi
  }
  void fileIsIntactAfterwards() {
    const int64_t size = 24 << 20;
    b_->add(url("size=" + std::to_string(size) + "&rate=2000000"), "film.mp4");
    QVERIFY(ready());
    const std::string address = watch();
    get(address, {"Range: bytes=20000000-20000999"});
    get(address, {"Range: bytes=9000000-9000999"});
    const HttpReply whole = get(address);
    QCOMPARE(whole.status, 200L);
    const QByteArray expected = TestServer::body(size);
    QVERIFY(whole.body == expected);
    QTRY_COMPARE_WITH_TIMEOUT(state(), QString("done"), 20000);
    QFile f(path("in/Video/film.mp4"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(f.readAll() == expected);
    QCOMPARE(get(address, {"Range: bytes=5-9"}).body, expected.mid(5, 5));  // bitince de aynı adres çalışır
  }
  void realVideoPlaysWhileDownloading() {
    // Dizini sonda duran mp4: oynatıcı önce sona, sonra başa atlar.
    QCOMPARE(run("ffmpeg", {"-loglevel", "error", "-f", "lavfi", "-i", "testsrc2=duration=20:size=1280x720:rate=25", "-c:v", "libx264", "-preset", "ultrafast",
                            "-b:v", "16M", "-minrate", "16M", "-maxrate", "16M", "-bufsize", "16M", "-x264-params", "nal-hrd=cbr", path("v.mp4")}), 0);
    b_->add(url("rate=700000&file=" + path("v.mp4").toStdString()), "v.mp4");
    QVERIFY(ready());
    const QString address = QString::fromStdString(watch());
    QByteArray first, direct;
    const QStringList tail{"-frames:v", "25", "-f", "md5", "-"};
    QCOMPARE(run("ffmpeg", QStringList{"-loglevel", "error", "-i", address} + tail, &first), 0);
    QCOMPARE(state(), QString("active"));
    QCOMPARE(run("ffmpeg", QStringList{"-loglevel", "error", "-i", path("v.mp4")} + tail, &direct), 0);
    QVERIFY(first.startsWith("MD5="));
    QCOMPARE(first, direct);
  }
  void unknownSizeIsStreamed() {
    b_->add(url("size=3000000&nolength=1&rate=1500000"), "film.mp4");
    QVERIFY(ready());
    const HttpReply r = get(watch());
    QVERIFY(!r.headers.contains("content-length"));
    QVERIFY(r.body == TestServer::body(3000000));
  }
  void growingVideoFile() {
    b_->addVideo("https://video.test/yavas", "", "best", "now");
    QVERIFY(ready());
    QCOMPARE(get(watch()).body, QByteArray(1000, 'x'));
  }
  void growingVideoWithUnknownSize() {
    b_->addVideo("https://video.test/yavascanli", "", "best", "now");
    QVERIFY(ready());
    QCOMPARE(get(watch()).body, QByteArray(1000, 'x'));
  }
  void separateStreamsCannotBeWatched() {
    b_->addVideo("https://video.test/yavasayri", "", "best", "now");
    QTRY_VERIFY(row(DownloadModel::ProgressRole).toDouble() > 0.2);
    QVERIFY(!row(DownloadModel::WatchableRole).toBool());
    QVERIFY(b_->watch(id()).contains("bitmesini"));
  }
  void onlyMediaIsOffered() {
    b_->add(url("size=9000000&rate=300000"), "a.zip");
    QTRY_VERIFY(row(DownloadModel::ProgressRole).toDouble() > 0);
    QVERIFY(!row(DownloadModel::WatchableRole).toBool());
  }
  void strangersAreRefused() {
    b_->add(url("size=9000000&rate=300000"), "film.mp4");
    QVERIFY(ready());
    const std::string address = watch(), base = address.substr(0, address.find('/', 8));
    for (const std::string& bad : {base + "/", base + "/0123/film.mp4", base + "/../../etc/passwd"}) QCOMPARE(get(bad).status, 404L);
    QCOMPARE(get(address, {"Range: bytes=99999999-"}).status, 416L);
  }
  void removingEndsPlayback() {
    b_->add(url("size=90000000&rate=300000"), "film.mp4");
    QVERIFY(ready());
    const std::string address = watch();
    auto f = std::async(std::launch::async, [=] { return httpGet(address); });
    QTest::qWait(700);
    b_->remove(id(), false);
    QVERIFY(QTest::qWaitFor([&] { return finished(f); }, 5000));
    QVERIFY(f.get().result != CURLE_OK);
  }
  void missingPlayerIsExplained() {
    qputenv("KEPCE_PLAYER", "/yok/oynatici");
    b_->add(url("size=9000000&rate=300000"), "film.mp4");
    QVERIFY(ready());
    QVERIFY(b_->watch(id()).contains("mpv"));
  }
};
QTEST_MAIN(TestWatch)
#include "test_watch.moc"
