#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "filename.h"
using namespace kepce;
#define EQ(a, b) QCOMPARE(QString::fromStdString(a), QString::fromUtf8(b))

class TestFilename : public QObject {
  Q_OBJECT
 private slots:
  void windowsNames() {
    QCOMPARE(kepce::windowsName("a: b?.mp4"), std::string("a_ b_.mp4"));
    QCOMPARE(kepce::windowsName("CON.txt"), std::string("_CON.txt"));
    QCOMPARE(kepce::windowsName("com1"), std::string("_com1"));
    QCOMPARE(kepce::windowsName("company.pdf"), std::string("company.pdf"));
    QCOMPARE(kepce::windowsName("bitti... "), std::string("bitti"));
    QCOMPARE(kepce::windowsName("..."), std::string("indirme"));
    QCOMPARE(kepce::windowsName("şarkı.mp3"), std::string("şarkı.mp3"));
  }
  void sanitizes() {
    EQ(sanitizeFilename("../../etc/passwd"), "passwd");
    EQ(sanitizeFilename("a\x01/b\n.zip"), "b.zip");
    EQ(sanitizeFilename("C:\\x\\y.exe"), "y.exe");
    EQ(sanitizeFilename(".."), "indirme");
    EQ(sanitizeFilename(""), "indirme");
    EQ(sanitizeFilename("klasor/"), "indirme");
  }
  void replacesInvalidUtf8() {
    const QString s = QString::fromStdString(sanitizeFilename("a\xff" "b.zip"));
    QCOMPARE(s, "a_b.zip");
  }
  void picksFromDisposition() {
    EQ(pickFilename("attachment; filename=\"x.pdf\"; filename*=UTF-8''%C3%B6dev%20%C5%9Fubat.pdf", ""),
       "ödev şubat.pdf");
    EQ(pickFilename("attachment; filename=\"a;b.pdf\"", ""), "a;b.pdf");
    EQ(pickFilename("attachment; filename=duz.pdf", ""), "duz.pdf");
    EQ(pickFilename("attachment; filename*=UTF-8''..%2F..%2Fkotu.sh", ""), "kotu.sh");
  }
  void picksFromUrl() {
    EQ(pickFilename("", "https://a.b/yol/dosya%20bir.zip?x=1"), "dosya bir.zip");
    EQ(pickFilename("inline", "https://a.b/c.zip#d/e"), "c.zip");
    EQ(pickFilename("", "https://a.b"), "indirme");
    EQ(pickFilename("", "https://a.b/?q=x/y"), "indirme");
  }
  void truncatesLongNames() {
    std::string raw;
    for (int i = 0; i < 200; ++i) raw += "ş";
    const std::string out = sanitizeFilename(raw + ".pdf");
    QVERIFY(out.size() <= 240);
    QVERIFY(out.size() > 230);
    QVERIFY(out.ends_with(".pdf"));
    QVERIFY(QString::fromStdString(out).toStdString() == out);
    QVERIFY(!QString::fromStdString(out).contains(QChar::ReplacementCharacter));
  }
  void uniqueNames() {
    QTemporaryDir d;
    const std::filesystem::path dir = d.path().toStdString();
    auto touch = [&](const char* n) { QFile f(d.filePath(n)); QVERIFY(f.open(QIODevice::WriteOnly)); };
    EQ(uniquePath(dir, "a.zip").filename().string(), "a.zip");
    touch("a.zip");
    EQ(uniquePath(dir, "a.zip").filename().string(), "a (1).zip");
    touch("a (1).zip.kepce-part");
    EQ(uniquePath(dir, "a.zip").filename().string(), "a (2).zip");
    touch("a.tar.gz");
    EQ(uniquePath(dir, "a.tar.gz").filename().string(), "a (1).tar.gz");
    touch(".gizli");
    EQ(uniquePath(dir, ".gizli").filename().string(), ".gizli (1)");
  }
};
QTEST_APPLESS_MAIN(TestFilename)
#include "test_filename.moc"
