#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "backend.h"
#include "server_fixture.h"

class TestHistory : public QObject {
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
  qint64 id(int r = 0) const { return b_->downloads()->index(r, 0).data(DownloadModel::IdRole).toLongLong(); }
  void finish(const char* q, const char* name = "") {
    const int before = b_->counts()["done"].toInt();
    QCOMPARE(b_->add(url(q), name), QString());
    QTRY_COMPARE(b_->counts()["done"].toInt(), before + 1);
  }

 private slots:
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    now_ = QDateTime(QDate(2026, 12, 12), QTime(20, 0));
    qputenv("KEPCE_YTDLP", FAKE_YTDLP);
    qputenv("FAKE_LOG", tmp_->filePath("log").toUtf8());
    open();
  }
  void cleanup() { b_.reset(); }

  void warnsEvenAfterListIsCleared() {
    QVERIFY(b_->previousDownload(url("size=10")).isEmpty());
    finish("size=10", "not.pdf");
    for (int c = 0; c < 6; ++c) b_->clearFinished(c);
    b_.reset();
    now_ = now_.addDays(40);
    open();
    const QVariantMap p = b_->previousDownload(url("size=10"));
    QCOMPARE(p["name"].toString(), QString("not.pdf"));
    QCOMPARE(p["date"].toString(), QString("12 Aralık 2026"));
    QVERIFY(p["exists"].toBool());
    QVERIFY(QFile::remove(p["path"].toString()));
    QVERIFY(!b_->previousDownload(url("size=10"))["exists"].toBool());
    QVERIFY(b_->previousDownload(url("size=11")).isEmpty());
    QVERIFY(b_->previousDownload("bozuk").isEmpty());
  }
  void renamesFinishedFile() {
    finish("size=10&n=1", "eski.pdf");
    finish("size=10&n=2", "var.pdf");
    const auto name = [&](int r) { return b_->downloads()->index(r, 0).data(DownloadModel::NameRole).toString(); };
    const QString folder = QFileInfo(b_->previousDownload(url("size=10&n=1"))["path"].toString()).path();
    QVERIFY(b_->rename(id(1), "var").contains("aynı adda"));
    QVERIFY(!b_->rename(id(1), "  ").isEmpty());
    QCOMPARE(b_->rename(id(1), "Ders 1/2: çalışma.pdf"), QString());
    QTRY_VERIFY(name(1).startsWith("Ders 1-2") && name(1).endsWith("çalışma.pdf"));
    QVERIFY(QFile::exists(folder + "/" + name(1)));
    QVERIFY(!QFile::exists(folder + "/eski.pdf"));
    b_.reset();
    open();  // ad kalıcı
    QVERIFY(name(1).startsWith("Ders 1-2"));
    QVERIFY(b_->previousDownload(url("size=10&n=1"))["exists"].toBool());
    QVERIFY(QFile::remove(folder + "/" + name(1)));
    QVERIFY(b_->rename(id(1), "yeni").contains("yerinde yok"));
  }
  void renamesFinishedVideo() {
    b_->addVideo("https://video.test/1", "", "best", "now");
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    QCOMPARE(b_->rename(id(), "Bölüm 5"), QString());
    b_.reset();
    open();
    QCOMPARE(b_->downloads()->index(0, 0).data(DownloadModel::NameRole).toString(), QString("Bölüm 5.mp4"));
    QVERIFY(QFile::exists(tmp_->filePath("in/Video/Bölüm 5.mp4")));
  }
  void videoQualityAndClipMatter() {
    b_->addVideo("https://video.test/1", "", "best", "now");
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    QVERIFY(!b_->previousDownload("https://video.test/1", "best").isEmpty());
    QVERIFY(b_->previousDownload("https://video.test/1", "audio").isEmpty());
    QVERIFY(b_->previousDownload("https://video.test/1", "best", "0:10", "0:20").isEmpty());
  }
  void addressesAreNotReadableOnDisk() {
    finish("size=10&token=cokgizli");
    QFile f(tmp_->filePath("gecmis.jsonl"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(!f.readAll().contains("cokgizli"));
#ifndef _WIN32  // Windows'ta kullanıcı klasörü zaten başkalarına kapalıdır
    QCOMPARE(f.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
#endif
  }
  void browserDownloadMentionsEarlierOne() {
    finish("size=5000", "a.bin");
    QSignalSpy started(b_.get(), &Backend::browserDownloadStarted);
    BrowserDownload d;
    d.url = url("size=5000");
    b_->addFromBrowser(d, [](qint64, const QString&) {});
    QTRY_COMPARE(started.size(), 1);
    QCOMPARE(started[0][1].toString(), QString("Bunu 12 Aralık günü de indirmiştin."));
  }
  void monthlySummary() {
    finish("size=3145728", "film.mp4");
    finish("size=1048576", "sarki.mp3");
    now_ = QDateTime(QDate(2027, 1, 2), QTime(9, 0));
    finish("size=2097152", "kitap.pdf");
    const QVariantMap january = b_->monthSummary(0), december = b_->monthSummary(1);
    QCOMPARE(january["title"].toString(), QString("Ocak 2027"));
    QCOMPARE(january["count"].toInt(), 1);
    QVERIFY(january["hasOlder"].toBool() && !december["hasOlder"].toBool());
    QCOMPARE(december["title"].toString(), QString("Aralık 2026"));
    QCOMPARE(december["count"].toInt(), 2);
    QCOMPARE(december["sizeText"].toString(), QString("4,0 MB"));
    const QVariantMap top = december["categories"].toList().at(0).toMap();
    QCOMPARE(top["name"].toString(), QString("Video"));
    QCOMPARE(top["share"].toDouble(), 0.75);
    QCOMPARE(december["sites"].toList().at(0).toMap()["name"].toString(), QString("127.0.0.1"));
    b_->clearHistory();
    QCOMPARE(b_->monthSummary(0)["count"].toInt(), 0);
    QVERIFY(QFileInfo::exists(tmp_->filePath("in/Video/film.mp4")));
  }
  void oldDownloadsAreImportedOnce() {
    finish("size=10", "eski.pdf");
    b_.reset();
    QVERIFY(QFile::remove(tmp_->filePath("gecmis.jsonl")));
    open();
    QVERIFY(!b_->previousDownload(url("size=10")).isEmpty());
    b_->clearHistory();
    b_.reset();
    open();
    QVERIFY(b_->previousDownload(url("size=10")).isEmpty());  // temizlenen geri gelmez
  }
  void brokenLinesAreSkipped() {
    b_.reset();
    QFile f(tmp_->filePath("gecmis.jsonl"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("bozuk\n{\"zaman\":\"2026-12-01T10:00:00\",\"ad\":\"a\",\"boyut\":5,\"tur\":99,\"site\":\"x.com\"}\n{\"zam");
    f.close();
    open();
    QCOMPARE(b_->monthSummary(0)["count"].toInt(), 1);
    finish("size=10");
    b_.reset();
    open();
    QCOMPARE(b_->monthSummary(0)["count"].toInt(), 2);
  }
  void siteNames() {
    QCOMPARE(History::siteOf("https://dl2.cdn.ornek.com/x"), QString("ornek.com"));
    QCOMPARE(History::siteOf("https://www.okul.edu.tr/x"), QString("okul.edu.tr"));
    QCOMPARE(History::siteOf("http://10.0.0.1:80/x"), QString("10.0.0.1"));
    QCOMPARE(History::siteOf("http://localhost/x"), QString("localhost"));
  }

  void folderRules() {
    const QString dir = tmp_->filePath("Özel");
    QCOMPARE(b_->setFolderRule("https://www.Ornek.com/sayfa", QUrl::fromLocalFile(dir).toString()), QString());
    QCOMPARE(b_->folderRules().size(), 1);
    QCOMPARE(b_->suggestedFolder("a.mp4", "https://dl.ornek.com/a.mp4"), dir);
    QVERIFY(b_->suggestedFolder("a.mp4", "https://kotuornek.com/a.mp4").endsWith("in/Video"));
    QCOMPARE(b_->setFolderRule("dl.ornek.com", "/tmp/dl"), QString());
    QCOMPARE(b_->suggestedFolder("a.mp4", "https://dl.ornek.com/a.mp4"), QString("/tmp/dl"));  // özel olan kazanır
    QVERIFY(!b_->setFolderRule("ornek", dir).isEmpty() && !b_->setFolderRule("a.com", "goreli/yol").isEmpty());
    b_->setFolderRule("dl.ornek.com", "");
    b_->setFolderRule("ornek.com", "");
    QCOMPARE(b_->folderRules().size(), 0);
  }
  void ruleDecidesWhereFilesLand() {
    b_->setFolderRule("127.0.0.1", tmp_->filePath("Kural"));
    b_.reset();
    open();  // kural kalıcıdır
    finish("size=10", "a.mp4");
    QVERIFY(QFileInfo::exists(tmp_->filePath("Kural/a.mp4")));
    b_->setFolderRule("video.test", tmp_->filePath("Videolar"));
    b_->addVideo("https://video.test/1", "", "best", "now");
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    QCOMPARE(QDir(tmp_->filePath("Videolar")).entryList(QDir::Files).size(), 1);
  }
  void pageSiteCountsForCdnFiles() {
    b_->setFolderRule("site.test", tmp_->filePath("Site"));
    BrowserDownload d;
    d.url = url("size=10");
    d.referer = "https://www.site.test/indir";
    b_->addFromBrowser(d, [](qint64, const QString&) {});
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    QCOMPARE(QDir(tmp_->filePath("Site")).entryList(QDir::Files).size(), 1);
  }
};
QTEST_MAIN(TestHistory)
#include "test_history.moc"
