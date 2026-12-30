#include <QTest>

#include "http_headers.h"
using namespace kepce;

class TestHeaders : public QObject {
  Q_OBJECT
 private slots:
  void contentRange() {
    const auto r = parseContentRange("bytes 5-9/100");
    QVERIFY(r);
    QCOMPARE(r->begin, 5);
    QCOMPARE(r->end, 10);
    QCOMPARE(r->total, 100);
    QCOMPARE(parseContentRange("bytes 0-9/*")->total, -1);
    for (const char* bad : {"bytes 9-5/100", "bytes 0-100/100", "", "bytes */100", "bytes -1-5/9", "bytes 0-9",
                            "bytes 0-99999999999999999999/*", "items 0-1/2", "bytes 0-9/10x"})
      QVERIFY2(!parseContentRange(bad), bad);
  }
  void retryAfter() {
    QCOMPARE(parseRetryAfter("7", 0)->count(), 7);
    QCOMPARE(parseRetryAfter("99999", 0)->count(), 300);
    QCOMPARE(parseRetryAfter("Thu, 01 Jan 1970 00:01:00 GMT", 10)->count(), 50);
    QCOMPARE(parseRetryAfter("Thu, 01 Jan 1970 00:01:00 GMT", 100)->count(), 0);
    QVERIFY(!parseRetryAfter("yarin", 0));
    QVERIFY(!parseRetryAfter("", 0));
  }
  void ifRange() {
    const std::string date = "Tue, 01 Dec 2026 10:00:00 GMT";
    QVERIFY(ifRangeValue("W/\"a\"", date) == date);
    QVERIFY(ifRangeValue("\"a\"", "x") == "\"a\"");
    QVERIFY(ifRangeValue("", "").empty());
  }
};
QTEST_APPLESS_MAIN(TestHeaders)
#include "test_headers.moc"
