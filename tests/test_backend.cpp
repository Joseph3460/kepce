#include <QClipboard>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "backend.h"
#include "server_fixture.h"

class TestBackend : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<TestServer> server_;
  std::unique_ptr<Backend> b_;
  QString url(const char* q) const { return QString::fromStdString(server_->url(q)); }
  QVariant row(int r, int role) const { return b_->downloads()->index(r, 0).data(role); }
  qint64 idAt(int r) const { return row(r, DownloadModel::IdRole).toLongLong(); }
  QString stateAt(int r) const { return row(r, DownloadModel::StateRole).toString(); }
  void open() {
    b_ = std::make_unique<Backend>(tmp_->filePath("k.db"), tmp_->filePath("k.conf"));
    b_->setDownloadFolder(tmp_->filePath("in"));
  }

 private slots:
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    server_ = std::make_unique<TestServer>();
    open();
  }
  void cleanup() { b_.reset(); }

  void downloadsIntoCategoryFolder() {
    QSignalSpy done(b_.get(), &Backend::downloadFinished);
    QCOMPARE(b_->add(url("size=1000&cd=attachment;%20filename=a.pdf")), QString());
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(done[0][1].toString(), "a.pdf");
    QVERIFY(QFile::exists(tmp_->filePath("in/Belge/a.pdf")));
    QCOMPARE(stateAt(0), "done");
    QVERIFY(row(0, DownloadModel::DetailRole).toString().contains("1000 B"));
    QCOMPARE(b_->counts()["done"].toInt(), 1);
  }
  void flatFolderWhenSortingIsOff() {
    b_->setSortIntoFolders(false);
    b_->add(url("size=10&cd=attachment;%20filename=a.pdf"));
    QTRY_VERIFY(QFile::exists(tmp_->filePath("in/a.pdf")));
  }
  void explicitFolderAndName() {
    b_->add(url("size=10"), "ödev.pdf", tmp_->filePath("özel"));
    QTRY_VERIFY(QFile::exists(tmp_->filePath("özel/ödev.pdf")));
  }
  void rejectsBadLinksAndDuplicates() {
    QVERIFY(!b_->add("merhaba").isEmpty());
    QVERIFY(!b_->add("ftp://a/b").isEmpty());
    QVERIFY(!b_->add("").isEmpty());
    const QString u = url("size=8388608&rate=100000");
    QCOMPARE(b_->add("  " + u + "\n"), QString());
    QVERIFY(!b_->add(u).isEmpty());
    QTRY_COMPARE(b_->downloads()->rowCount(), 1);
  }
  void addForLater() {
    b_->add(url("size=10"), {}, {}, "later");
    QTRY_COMPARE(stateAt(0), "paused");
    b_->resume(idAt(0));
    QTRY_COMPARE(stateAt(0), "done");
  }
  void showsProgress() {
    b_->add(url("size=8388608&rate=200000"));
    QTRY_VERIFY(row(0, DownloadModel::ProgressRole).toDouble() > 0);
    QTRY_VERIFY(row(0, DownloadModel::DetailRole).toString().contains("/sn"));
    QTRY_VERIFY(row(0, DownloadModel::DetailRole).toString().contains("kaldı"));
    QTRY_VERIFY(!b_->speedText().isEmpty());
    b_->pauseAll();
    QTRY_COMPARE(stateAt(0), "paused");
    QTRY_VERIFY(b_->speedText().isEmpty());
  }
  void errorsSuggestAFix_data() {
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<QString>("fix");
    QTest::newRow("404") << QByteArray("status=404") << "refresh";
    QTest::newRow("bozuk yanıt") << QByteArray("size=10&bad_range=1") << "retry";
  }
  void errorsSuggestAFix() {
    QFETCH(QByteArray, query);
    QFETCH(QString, fix);
    QSignalSpy failed(b_.get(), &Backend::downloadFailed);
    b_->add(url(query));
    QTRY_COMPARE(stateAt(0), "error");
    QCOMPARE(row(0, DownloadModel::FixRole).toString(), fix);
    QCOMPARE(failed.size(), 1);
  }
  void filters() {
    b_->add(url("size=10&cd=attachment;%20filename=a.pdf"));
    b_->add(url("size=10&cd=attachment;%20filename=film.mkv"));
    b_->add(url("size=8388608&rate=100000&cd=attachment;%20filename=b.zip"));
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    QTRY_COMPARE(b_->counts()["active"].toInt(), 1);
    auto* f = b_->downloads();
    f->setProperty("group", "done");
    QCOMPARE(f->rowCount(), 2);
    f->setProperty("category", int(kepce::Category::Video));
    QCOMPARE(f->rowCount(), 1);
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), "film.mkv");
    f->setProperty("group", "all");
    f->setProperty("category", -1);
    f->setProperty("search", "A.PDF");
    QCOMPARE(f->rowCount(), 1);
  }
  void newestFirst() {
    b_->add(url("size=10"), "bir");
    b_->add(url("size=10&x=1"), "iki");
    QTRY_COMPARE(b_->downloads()->rowCount(), 2);
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), "iki");
  }
  void removeKeepsFinishedFile() {
    b_->add(url("size=10"), "a.txt", tmp_->filePath("x"));
    QTRY_COMPARE(stateAt(0), "done");
    b_->remove(idAt(0), false);
    QCOMPARE(b_->downloads()->rowCount(), 0);
    QVERIFY(QFile::exists(tmp_->filePath("x/a.txt")));
  }
  void removeDeletesPartFile() {
    b_->add(url("size=8388608&rate=100000"), "a.txt", tmp_->filePath("x"));
    QTRY_VERIFY(QFile::exists(tmp_->filePath("x/a.txt.kepce-part")));
    b_->remove(idAt(0), false);
    QTRY_VERIFY(!QFile::exists(tmp_->filePath("x/a.txt.kepce-part")));
    QTest::qWait(700);  // geç gelen güncelleme satırı geri getirmemeli
    QCOMPARE(b_->downloads()->rowCount(), 0);
  }
  void clearFinishedLeavesOthers() {
    b_->add(url("size=10"));
    b_->add(url("status=404"));
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    QTRY_COMPARE(b_->counts()["waiting"].toInt(), 1);
    for (int c = 0; c < b_->categories().size(); ++c) b_->clearFinished(c);
    QCOMPARE(b_->downloads()->rowCount(), 1);
    QCOMPARE(stateAt(0), "error");
  }
  void clearFinishedOnlyInCategory() {
    b_->add(url("size=10&n=1"), "a.mp4");
    b_->add(url("size=10&n=2"), "b.pdf");
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    QCOMPARE(b_->categories()[0].toMap()["done"].toInt(), 1);
    b_->clearFinished(0);  // Video
    QCOMPARE(b_->downloads()->rowCount(), 1);
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), QString("b.pdf"));
  }
  void openMissingFileExplains() {
    b_->add(url("size=10"), "a.txt", tmp_->filePath("x"));
    QTRY_COMPARE(stateAt(0), "done");
    QFile::remove(tmp_->filePath("x/a.txt"));
    QVERIFY(!b_->openFile(idAt(0)).isEmpty());
    QVERIFY(!b_->openFolder(idAt(0)).isEmpty());
  }
  void continuesAfterReopening() {
    b_->setMaxActive(5);
    b_->add(url("size=3000000&rate=300000"));
    QTRY_VERIFY(row(0, DownloadModel::ProgressRole).toDouble() > 0.1);
    b_.reset();
    server_->set("rate=0");
    open();
    QCOMPARE(b_->maxActive(), 5);
    QTRY_COMPARE(stateAt(0), "done");
  }
  void clipboard() {
    QGuiApplication::clipboard()->setText(" https://a.b/c.zip \n");
    QCOMPARE(b_->clipboardUrl(), "https://a.b/c.zip");
    QGuiApplication::clipboard()->setText("alışveriş listesi");
    QCOMPARE(b_->clipboardUrl(), QString());
    QCOMPARE(b_->suggestedName("https://a.b/film%20bir.mp4?x"), "film bir.mp4");
    QCOMPARE(b_->suggestedFolder("a.mp4"), tmp_->filePath("in/Video"));
  }
};
QTEST_MAIN(TestBackend)
#include "test_backend.moc"
