// Yüklü bir makinede (özellikle Windows'ta) yardımcı programların açılması saniyeler sürebilir.
// QTRY_* beklemeleri yalnızca başarısızlıkta uzar; geçen testlerin süresi değişmez.
#include <QTest>

static const bool patient = [] {
  QTest::defaultTryTimeout = std::chrono::seconds(20);
  return true;
}();
