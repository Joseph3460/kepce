#include <QTest>

#include "server_fixture.h"

class TestServerTest : public QObject {
  Q_OBJECT
 private slots:
  void fullBody() {
    TestServer s;
    const HttpReply r = httpGet(s.url("size=200000&seed=3&cd=attachment"));
    QCOMPARE(r.status, 200);
    QVERIFY(r.body == TestServer::body(200000, 3));
    QCOMPARE(r.headers.at("content-disposition"), std::string("attachment"));
  }
  void range() {
    TestServer s;
    HttpReply r = httpGet(s.url("size=100"), {"Range: bytes=5-9"});
    QCOMPARE(r.status, 206);
    QCOMPARE(r.headers.at("content-range"), std::string("bytes 5-9/100"));
    QCOMPARE(r.body, TestServer::body(100).mid(5, 5));
    r = httpGet(s.url("size=100&range=0"), {"Range: bytes=5-9"});
    QCOMPARE(r.status, 200);
    QCOMPARE(r.body.size(), 100);
  }
  void ifRange() {
    TestServer s;
    const std::string u = s.url("size=100&etag=%22a%22");
    QCOMPARE(httpGet(u, {"Range: bytes=5-", "If-Range: \"a\""}).status, 206);
    const HttpReply r = httpGet(u, {"Range: bytes=5-", "If-Range: \"b\""});
    QCOMPARE(r.status, 200);
    QCOMPARE(r.body.size(), 100);
    // Zayıf ETag If-Range ile hiçbir zaman eşleşmez.
    QCOMPARE(httpGet(s.url("size=100&etag=W/%22a%22"), {"Range: bytes=5-", "If-Range: W/\"a\""}).status, 200);
  }
  void faults() {
    TestServer s;
    const std::string drop = s.url("size=100000&drop_after=1000&drop_times=1");
    HttpReply r = httpGet(drop);
    QCOMPARE(r.result, CURLE_PARTIAL_FILE);
    QCOMPARE(r.body.size(), 1000);
    QCOMPARE(httpGet(drop).body.size(), 100000);
    QCOMPARE(httpGet(s.url("status=404")).status, 404);
    QCOMPARE(httpGet(s.url("size=0&empty416=1"), {"Range: bytes=0-"}).status, 416);
    QCOMPARE(httpGet(s.url("size=5000&nolength=1")).body.size(), 5000);
    r = httpGet(s.url("size=100&bad_range=1"), {"Range: bytes=5-9"});
    QVERIFY(r.headers.at("content-range") != "bytes 5-9/100");
    r = httpGet(s.url("size=10&max_conn=0&over_status=429"));
    QCOMPARE(r.status, 429);
    QCOMPARE(r.headers.at("retry-after"), std::string("1"));
  }
  void setOverridesAndLog() {
    TestServer s;
    s.set("size=7&seed=9");
    QCOMPARE(httpGet(s.url("size=100"), {"Cookie: a=b"}).body, TestServer::body(7, 9));
    const QJsonArray log = s.log();
    QCOMPARE(log.size(), 1);
    QCOMPARE(log[0]["headers"]["cookie"].toString(), "a=b");
    QCOMPARE(log[0]["sent"].toInt(), 7);
  }
};
QTEST_GUILESS_MAIN(TestServerTest)
#include "test_server.moc"
