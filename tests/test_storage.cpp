#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <memory>
#include <system_error>

#include "part_file.h"
#include "store.h"
using namespace kepce;
namespace fs = std::filesystem;

class TestStorage : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  fs::path dir() const { return tmp_->path().toStdString(); }
  QByteArray read(const fs::path& p) const {
    QFile f(QString::fromStdString(p.string()));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<yok>");
  }
  void put(const char* name, const QByteArray& data) const {
    QFile f(tmp_->filePath(name));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
  }
  static DownloadRecord sample() {
    DownloadRecord r;
    r.request = {"https://a.b/c", "/tmp/ü", "ad", "gizli-cerez=1", "https://a.b/", "UA", 5};
    r.finalPath = "/tmp/ü/ad";
    r.state = State::Downloading;
    r.error = ErrorCode::Network;
    r.httpStatus = 503;
    r.size = 100;
    r.resumable = true;
    r.etag = "\"e\"";
    r.lastModified = "dün";
    r.segments = {{0, 50, 10}, {50, 100, 50}};
    return r;
  }

 private slots:
  void init() { tmp_ = std::make_unique<QTemporaryDir>(); }

  void writesAndFinishes() {
    PartFile f = PartFile::create(dir(), "a.zip", 6);
    QCOMPARE(fs::file_size(f.partPath()), 6u);
    f.write(3, "def", 3);
    f.write(0, "abc", 3);
    const fs::path out = f.finish();
    QVERIFY(out == dir() / "a.zip");
    QCOMPARE(read(out), "abcdef");
    QCOMPARE(QDir(tmp_->path()).entryList(QDir::Files).size(), 1);
  }
  void reopens() {
    { PartFile f = PartFile::create(dir(), "a", 4); f.write(0, "ab", 2); }
    PartFile f = PartFile::open(dir() / "a");
    f.write(2, "cd", 2);
    QCOMPARE(read(f.finish()), "abcd");
    QVERIFY_THROWS_EXCEPTION(std::system_error, PartFile::open(dir() / "yok"));
  }
  void sameNameGetsDifferentPaths() {
    PartFile a = PartFile::create(dir(), "a.zip", 1);
    PartFile b = PartFile::create(dir(), "a.zip", 1);
    QVERIFY(a.finalPath() != b.finalPath());
  }
  void finishNeverOverwrites() {
    PartFile f = PartFile::create(dir(), "a.zip", 3);
    f.write(0, "new", 3);
    put("a.zip", "old");
    QVERIFY(f.finish() == dir() / "a (1).zip");
    QCOMPARE(read(dir() / "a.zip"), "old");
    QCOMPARE(read(dir() / "a (1).zip"), "new");
  }
  void refusesWhenDiskIsTooSmall() {
    try {
      PartFile::create(dir(), "a", INT64_MAX / 2);
      QFAIL("hata bekleniyordu");
    } catch (const std::system_error& e) {
      QCOMPARE(e.code().value(), ENOSPC);
    }
    QVERIFY(QDir(tmp_->path()).isEmpty());
  }
  void createsMissingDirectory() {
    PartFile f = PartFile::create(dir() / "x" / "y", "a", -1);
    QVERIFY(fs::exists(dir() / "x" / "y" / "a.kepce-part"));
  }

  void storeRoundTrip() {
    DownloadRecord r = sample();
    {
      Store s(dir() / "alt" / "k.db");
      r.id = s.insert(r);
      QVERIFY(r.id > 0);
      r.segments = {{0, 100, 99}};
      s.save(r);
#ifndef _WIN32  // Windows'ta kullanıcı klasörü zaten başkalarına kapalıdır
      QCOMPARE(fs::status(dir() / "alt" / "k.db").permissions(), fs::perms::owner_read | fs::perms::owner_write);
#endif
    }
    Store s(dir() / "alt" / "k.db");
    QVERIFY(s.loadAll() == std::vector{r});
    s.remove(r.id);
    QVERIFY(s.loadAll().empty());
  }
  void storeIsExclusive() {
    auto s = std::make_unique<Store>(dir() / "k.db");
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, Store(dir() / "k.db"));
    s.reset();
    Store again(dir() / "k.db");
  }
  void finishedDownloadForgetsCookie() {
    Store s(dir() / "k.db");
    DownloadRecord r = sample();
    r.id = s.insert(r);
    r.state = State::Finished;
    s.save(r);
    QVERIFY(s.loadAll().at(0).request.cookie.empty());
    for (const auto& e : fs::directory_iterator(dir())) QVERIFY(!read(e.path()).contains("gizli-cerez"));
  }
};
QTEST_APPLESS_MAIN(TestStorage)
#include "test_storage.moc"
