#include <QTest>

#include "category.h"
#include "text.h"
using namespace kepce;

class TestCategory : public QObject {
  Q_OBJECT
 private slots:
  void byExtension() {
    QCOMPARE(categoryOf("film.MKV"), Category::Video);
    QCOMPARE(categoryOf("şarkı.flac"), Category::Music);
    QCOMPARE(categoryOf("a.tar.gz"), Category::Archive);
    QCOMPARE(categoryOf("ödev.pdf"), Category::Document);
    QCOMPARE(categoryOf("Kepce.AppImage"), Category::Program);
    QCOMPARE(categoryOf("cachyos.iso"), Category::Program);
    QCOMPARE(categoryOf("veri.xyz"), Category::Other);
    QCOMPARE(categoryOf("mp4"), Category::Other);
  }
  void mimeOnlyWhenExtensionIsUnknown() {
    QCOMPARE(categoryOf("izle", "video/mp4; x=1"), Category::Video);
    QCOMPARE(categoryOf("dinle", "Audio/mpeg"), Category::Music);
    QCOMPARE(categoryOf("a", "application/pdf"), Category::Document);
    QCOMPARE(categoryOf("a", "application/zip"), Category::Archive);
    QCOMPARE(categoryOf("a.zip", "video/mp4"), Category::Archive);
    QCOMPARE(categoryOf("a", "application/octet-stream"), Category::Other);
  }
  void texts() {
    QCOMPARE(sizeText(512), std::string("512 B"));
    QCOMPARE(sizeText(1536), std::string("1.5 KB"));
    QCOMPARE(sizeText(30.0 * (1 << 20)), std::string("30 MB"));
    QCOMPARE(timeText(72), std::string("1 dk 12 sn"));
    QCOMPARE(timeText(3700), std::string("1 sa 1 dk"));
    QVERIFY(errorText(ErrorCode::HttpStatus, 404).find("404") != std::string::npos);
  }
};
QTEST_APPLESS_MAIN(TestCategory)
#include "test_category.moc"
