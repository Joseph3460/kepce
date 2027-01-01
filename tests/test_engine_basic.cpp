#include "engine_fixture.h"
using namespace kepce;

class TestEngineBasic : public QObject {
  Q_OBJECT
 private slots:
  void downloads_data() {
    QTest::addColumn<QString>("query");
    QTest::addColumn<bool>("resumable");
    QTest::newRow("range") << "size=3000000&seed=5" << true;
    QTest::newRow("range yok") << "size=3000000&seed=5&range=0" << false;
    QTest::newRow("boyut bilinmiyor") << "size=3000000&seed=5&nolength=1" << false;
  }
  void downloads() {
    QFETCH(QString, query);
    QFETCH(bool, resumable);
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url(query.toStdString()), 1);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.content(id) == TestServer::body(3000000, 5));
    QCOMPARE(b.info(id).resumable, resumable);
    QCOMPARE(b.info(id).size, 3000000);
    QCOMPARE(b.info(id).downloaded, 3000000);
    QCOMPARE(b.files(), QStringList{"file.bin"});
    QCOMPARE(s.log().size(), 1);
  }
  void emptyFile_data() {
    QTest::addColumn<QString>("query");
    QTest::newRow("416") << "size=0&empty416=1";
    QTest::newRow("200") << "size=0";
    QTest::newRow("chunked") << "size=0&nolength=1";
  }
  void emptyFile() {
    QFETCH(QString, query);
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url(query.toStdString()));
    QVERIFY(b.reaches(id, State::Finished));
    QCOMPARE(b.content(id), QByteArray());
    QCOMPARE(b.files(), QStringList{"file.bin"});
  }
  void notFoundIsFinal() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("status=404"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::HttpStatus);
    QCOMPARE(b.info(id).httpStatus, 404);
    QTest::qWait(100);
    QCOMPARE(s.log().size(), 1);
    QVERIFY(b.files().isEmpty());
  }
  void rejectsOtherSchemes() {
    TestServer s;
    EngineBox b;
    for (const std::string& url : std::vector<std::string>{"ftp://a.b/c", "file:///etc/passwd", "", "http://",
                                                            s.url("redirect=file:///etc/passwd")}) {
      const auto id = b.add(url);
      QVERIFY(b.reaches(id, State::Error));
      QCOMPARE(b.info(id).error, ErrorCode::InvalidUrl);
    }
    QVERIFY(b.files().isEmpty());
  }
  void sameNameAtTheSameTime() {
    TestServer s;
    EngineBox b;
    const auto x = b.add(s.url("size=500000&seed=1&rate=2000000"));
    const auto y = b.add(s.url("size=500000&seed=2&rate=2000000"));
    QVERIFY(b.reaches(x, State::Finished));
    QVERIFY(b.reaches(y, State::Finished));
    QCOMPARE(b.files(), (QStringList{"file (1).bin", "file.bin"}));
    QVERIFY(b.content(x) == TestServer::body(500000, 1));
    QVERIFY(b.content(y) == TestServer::body(500000, 2));
  }
  void cookieStaysOnItsOwnSite() {
    TestServer first, second;
    EngineBox b;
    const QByteArray target = QUrl::toPercentEncoding(QString::fromStdString(second.url("size=10")));
    const auto id = b.add(first.url("redirect=" + target.toStdString()), 1, "oturum=gizli");
    QVERIFY(b.reaches(id, State::Finished));
    QCOMPARE(first.log()[0]["headers"]["cookie"].toString(), "oturum=gizli");
    QCOMPARE(second.log().size(), 1);
    QVERIFY(!second.log()[0]["headers"].toObject().contains("cookie"));
  }
  void windowsKnowsItCameFromInternet() {
#ifndef _WIN32
    QSKIP("İşaret yalnızca Windows'ta var.");
#endif
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=10"));
    QVERIFY(b.reaches(id, State::Finished));
    QFile mark(QString::fromStdString(b.info(id).finalPath.string()) + ":Zone.Identifier");
    QVERIFY(mark.open(QIODevice::ReadOnly));
    QVERIFY(mark.readAll().contains("ZoneId=3"));
  }
  void headersCannotBeInjected() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=10"), 1, "a=b\r\nX-Kotu: 1");
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(!s.log()[0]["headers"].toObject().contains("x-kotu"));
    QCOMPARE(s.log()[0]["headers"]["accept-encoding"].toString(), "identity");
  }
  void wrongContentRange() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=1000&bad_range=1"));
    QVERIFY(b.reaches(id, State::Error));
    QCOMPARE(b.info(id).error, ErrorCode::BadResponse);
  }
  void usesServerFilename() {
    TestServer s;
    EngineBox b;
    const auto id = b.add(s.url("size=10&cd=attachment;%20filename*=UTF-8''%25C3%25B6dev.pdf"));
    QVERIFY(b.reaches(id, State::Finished));
    QCOMPARE(b.files(), QStringList{"ödev.pdf"});
  }
};
QTEST_GUILESS_MAIN(TestEngineBasic)
#include "test_engine_basic.moc"
