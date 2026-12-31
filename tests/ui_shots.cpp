#include <QLibraryInfo>
#include <QStyleHints>
#include <QTranslator>
// Arayüzü görünmez bir ekranda açıp PNG'lerini kaydeder: ui_shots KLASÖR
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#include "backend.h"
#include "theme.h"
#include "server_fixture.h"

int problems = 0;
void onMessage(QtMsgType type, const QMessageLogContext&, const QString& text) {
  std::fprintf(stderr, "%s\n", qPrintable(text));
  if (type >= QtWarningMsg && text.contains("qrc:")) ++problems;  // QML uyarısı
}

int main(int argc, char** argv) {
  qInstallMessageHandler(onMessage);
  qputenv("KEPCE_TEST", "1");
  setupIcons();
  QApplication app(argc, argv);
#ifdef _WIN32
  if (argc > 2 && QString(argv[2]) == "koyu") app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);
#else
  QIcon::setThemeName(argc > 2 ? argv[2] : "breeze-dark");
#endif
  QTranslator turkish;
  if (turkish.load("qtbase_tr", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&turkish);
  const QDir out(argv[1]);
  QDir().mkpath(out.path());
  QTemporaryDir tmp;
  TestServer server;
  const auto write = [&](const char* name, const QByteArray& text) {
    QFile f(tmp.filePath(name));
    if (f.open(QIODevice::WriteOnly)) f.write(text);
    return f.fileName();
  };
  const QString release = write("yayin.json", R"({"tag_name":"2027.01.05","assets":[{"name":"yt-dlp.exe","size":23400000}]})");
  qputenv("KEPCE_YTDLP_RELEASES", QByteArray::fromStdString(server.url("file=" + release.toStdString())));
  Backend backend(tmp.filePath("k.db"), tmp.filePath("k.conf"));
  backend.setDownloadFolder(tmp.filePath("İndirilenler"));
  QQuickStyle::setStyle("org.kde.desktop");
  qmlRegisterSingletonInstance("Kepce.Backend", 1, 0, "Backend", &backend);
  QQmlApplicationEngine qml;
  qml.load(QUrl("qrc:/shots/Main.qml"));
  if (qml.rootObjects().isEmpty()) return 1;
  auto* window = qobject_cast<QQuickWindow*>(qml.rootObjects().first());
  const auto shot = [&](const char* name) {
    QTest::qWait(700);
    window->grabWindow().save(out.filePath(QString(name) + ".png"));
  };
  const auto dialog = [&](const char* method, QVariant a = {}) {
    QMetaObject::invokeMethod(window, method, Q_ARG(QVariant, a));
  };
  const auto url = [&](const char* q) { return QString::fromStdString(server.url(q)); };

  shot("1-bos");
  dialog("openAddDialog", "https://ornek.com/dosyalar/ders%20kayd%C4%B1.mp4");
  shot("2-link-ekle");
  QTest::keyClick(window, Qt::Key_Escape);
  backend.add(url("size=734003200&rate=400000&n=4"), "bekleyen.iso", {}, "later");
  backend.add(url("status=404"), "eski-link.zip");
  backend.add(url("size=18874368"), "kitap.pdf");
  backend.add(url("size=5242880&n=2"), "şarkı.flac");
  QTest::qWait(800);
  backend.add(url("size=419430400&rate=3000000"), "ders-kaydi.mp4");
  backend.add(url("nolength=1&size=209715200&rate=2000000"), "canli-kayit.ts");
  backend.add(url("size=209715200&rate=900000"), "oyun-yedegi-cok-uzun-bir-dosya-adi-olursa-ortadan-kisalir-mi-diye-bakiyoruz-2026.zip");
  QTest::qWait(6000);
  shot("3-liste");
  for (const char* name : {"settingsDialog", "removeDialog"}) {
    for (QObject* o : window->findChildren<QObject*>())
      if (QString(o->metaObject()->className()).startsWith(name[0] == 's' ? "SettingsDialog" : "RemoveDialog"))
        QMetaObject::invokeMethod(o, "open");
    shot(name[0] == 's' ? "4-ayarlar" : "5-iptal");
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::qWait(400);
  }
  // Kullanıcının yapacağı gibi: linki onayla, düğmelere bas.
  const auto check = [&](bool ok, const char* what) {
    std::fprintf(stderr, "%s: %s\n", ok ? "TAMAM" : "HATA", what);
    if (!ok) ++problems;
  };
  const auto status = [&] { return backend.downloads()->index(0, 0).data(DownloadModel::StateRole).toString(); };
  const auto click = [&](const char* text) {  // en üstteki eşleşen düğme
    QQuickItem* best = nullptr;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
      if (!i->isVisible()) return;
      if (i->property("text").toString() == text && i->inherits("QQuickAbstractButton") &&
          (!best || i->mapToScene({}).y() < best->mapToScene({}).y()))
        best = i;
      for (QQuickItem* c : i->childItems()) walk(c);
    };
    walk(window->contentItem());
    if (!best) return check(false, text);
    QTest::mouseClick(window, Qt::LeftButton, {}, best->mapToScene({best->width() / 2, best->height() / 2}).toPoint());
  };
  click("Telefona gönder");
  shot("14-telefon");
  if (!backend.phone()->url().isEmpty()) {
    QFile f(out.filePath("14-telefon.txt"));
    if (f.open(QIODevice::WriteOnly)) f.write(backend.phone()->url().toUtf8());
  }
  check(!backend.phone()->url().isEmpty() || PhoneShare::lanAddress().isNull(), "Telefona gönder penceresi");
  QTest::keyClick(window, Qt::Key_Escape);
  check(QTest::qWaitFor([&] { return backend.phone()->url().isEmpty(); }, 2000), "Pencere kapanınca paylaşım bitti");
  QTest::qWait(400);
  backend.stopWatchingActivity();
  backend.setActivity(ActivityWatcher::Game);
  shot("13-akilli-hiz");
  click("Yine de hızlı indir");
  check(QTest::qWaitFor([&] { return backend.slowReason().isEmpty(); }, 2000), "Yine de hızlı indir düğmesi");
  dialog("openAddDialog", url("size=419430400&rate=2000000&n=9"));
  QTest::qWait(400);
  QTest::keyClick(window, Qt::Key_Return);
  check(QTest::qWaitFor([&] { return backend.downloads()->rowCount() == 8 && status() == "queued"; }, 3000) ||
            status() == "active", "Enter ile indirme eklendi");
  QTest::qWait(500);
  click("Duraklat");
  check(QTest::qWaitFor([&] { return status() == "paused"; }, 3000), "Duraklat düğmesi");
  click("Sürdür");
  check(QTest::qWaitFor([&] { return status() == "queued" || status() == "active"; }, 3000), "Sürdür düğmesi");
  QTest::qWait(400);
  click("İptal et");
  QTest::qWait(500);
  click("İptal et ve sil");
  check(QTest::qWaitFor([&] { return backend.downloads()->rowCount() == 7; }, 3000), "İptal et düğmesi");
  // Zamanlama: açılır listeden "Seçtiğim saatte", sonra Zamanla.
  const auto find = [&](const char* type, const char* property, const QVariant& value) {
    QQuickItem* hit = nullptr;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
      if (!i->isVisible()) return;
      if (!hit && i->inherits(type) && i->property(property) == value) hit = i;
      for (QQuickItem* c : i->childItems()) walk(c);
    };
    walk(window->contentItem());
    return hit;
  };
  dialog("openAddDialog", url("size=1000&n=77"));
  QTest::qWait(400);
  if (QQuickItem* when = find("QQuickComboBox", "currentText", "Hemen")) {
    when->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Down);
  } else {
    check(false, "Ne zaman kutusu");
  }
  shot("9-zamanla");
  click("Zamanla");
  check(QTest::qWaitFor([&] { return status() == "scheduled"; }, 3000), "Seçilen saate zamanlandı");
  QTest::qWait(500);
  click("Saatler");
  QTest::qWait(500);
  shot("10-saatler");
  click("Yalnızca bu saatler arasında indir");
  click("Kaydet");
  check(QTest::qWaitFor([&] { return backend.windowText() == QString("02:00–07:00"); }, 3000), "İndirme saatleri açıldı");
  shot("11-zamanli-liste");
  backend.setWindow(false, "02:00", "07:00");
  QTest::qWait(300);
  click("Şimdi başlat");
  check(QTest::qWaitFor([&] { return status() != "scheduled"; }, 3000), "Şimdi başlat düğmesi");
  backend.remove(backend.downloads()->index(0, 0).data(DownloadModel::IdRole).toLongLong(), false);
  QTest::qWait(300);
  dialog("openAddDialog", "https://www.youtube.com/watch?v=jNQXAC9IVRw");
  shot("8-video-ekle");
  click("Yalnızca bir bölümünü indir");
  shot("12-bolum");
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  const auto findDialog = [&](const char* type) -> QObject* {
    for (QObject* o : window->findChildren<QObject*>())
      if (QString(o->metaObject()->className()).startsWith(type)) return o;
    qFatal("%s bulunamadı", type);
  };
  dialog("openAddDialog", url("size=18874368"));  // kitap.pdf olarak inmişti
  QTest::qWait(400);
  click("İndir");
  shot("17-daha-once");
  check(backend.downloads()->rowCount() == 7, "Aynı dosyada önce uyarıldı");
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  for (int row = 0; row < 7; ++row) {
    const auto index = backend.downloads()->index(row, 0);
    if (index.data(DownloadModel::NameRole).toString() == "kitap.pdf")
      QMetaObject::invokeMethod(findDialog("CheckDialog"), "ask", Q_ARG(QVariant, index.data(DownloadModel::IdRole)));
  }
  check(QTest::qWaitFor([&] { return !backend.checker()->running(); }, 8000) && backend.checker()->verdict() == "unknown", "Dosya denetlendi");
  shot("20-denetle");
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  click("Hepsi bitince bilgisayarı kapat");
  check(backend.shutdownWhenDone(), "Bitince kapat düğmesi");
  shot("21-bitince-kapat");
  click("Bitince kapanacak");
  check(!backend.shutdownWhenDone(), "Bitince kapat geri alındı");
  backend.setFolderRule("ornek.com", tmp.filePath("Dersler"));
  QMetaObject::invokeMethod(findDialog("RulesDialog"), "open");
  shot("18-kurallar");
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  QMetaObject::invokeMethod(findDialog("SummaryDialog"), "open");
  shot("19-aylik-ozet");
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  qputenv("KEPCE_YTDLP", FAKE_YTDLP);
  qputenv("FAKE_LOG", tmp.filePath("log").toUtf8());
  dialog("openAddDialog", "https://www.youtube.com/watch?v=a&list=PL1");
  QTest::qWait(400);
  click("Oynatma listesinin tamamını indir");
  shot("15-liste-sec");
  click("Videoları göster");
  check(QTest::qWaitFor([&] { return backend.playlist()->entries().size() == 3; }, 8000), "Oynatma listesi okundu");
  shot("16-oynatma-listesi");
  click("3 videoyu indir");
  check(QTest::qWaitFor([&] { return backend.downloads()->rowCount() == 10; }, 3000), "Liste indirmeye eklendi");
  for (int i = 0; i < 3; ++i)
    backend.remove(backend.downloads()->index(0, 0).data(DownloadModel::IdRole).toLongLong(), false);
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  // Eskimiş video indirici: satırdaki düğme günceller ve videoyu yeniden dener.
  const QString tool = tmp.filePath(QFileInfo(FAKE_YTDLP).fileName());
  QFile::copy(FAKE_YTDLP, tool);
  qputenv("KEPCE_YTDLP", tool.toUtf8());
  qputenv("FAKE_VERSION", write("surum", "2026.12.12").toUtf8());
  qputenv("FAKE_UPDATE", "ok");
  backend.addVideo("https://video.test/eskimis", "Eski indiriciyle video", "best");
  check(QTest::qWaitFor([&] { return backend.updateLabel() == QString("Güncelle (23 MB)"); }, 8000), "Güncelleme önerildi");
  shot("25-guncelle");
  click("Güncelle (23 MB)");
  check(QTest::qWaitFor([&] { return status() == "done"; }, 8000), "Güncellenip yeniden denendi");
  shot("26-guncellendi");
  backend.remove(backend.downloads()->index(0, 0).data(DownloadModel::IdRole).toLongLong(), false);
  QTest::qWait(300);
  dialog("openAddDialog", "bozuk link");
  QTest::qWait(400);
  QTest::keyClick(window, Qt::Key_Return);
  shot("7-hatali-link");
  bool warned = false;
  for (QObject* o : window->findChildren<QObject*>())
    warned |= QString(o->metaObject()->className()).startsWith("InlineMessage") && o->property("visible").toBool() &&
              o->property("text").toString().contains("http");
  std::function<void(QQuickItem*)> look = [&](QQuickItem* i) {
    if (!i->isVisible()) return;
    warned |= i->property("text").toString().startsWith("Geçerli bir link");
    for (QQuickItem* c : i->childItems()) look(c);
  };
  look(window->contentItem());
  check(warned, "Bozuk linkte uyarı görünüyor");
  check(backend.downloads()->rowCount() == 7, "Bozuk link eklenmedi");
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(400);
  if (QQuickItem* line = find("QQuickItemDelegate", "name", "ders-kaydi.mp4")) {
    QTest::mouseClick(window, Qt::RightButton, {}, line->mapToScene({200, 20}).toPoint());
    shot("23-sag-tik");
    if (QQuickItem* entry = find("QQuickMenuItem", "text", "Yeniden adlandır…"))
      QTest::mouseClick(window, Qt::LeftButton, {}, entry->mapToScene({entry->width() / 2, entry->height() / 2}).toPoint());
    QTest::qWait(600);
    for (const char c : std::string("Ders 5")) QTest::keyClick(window, c);
    shot("24-yeniden-adlandir");
    QTest::keyClick(window, Qt::Key_Return);
  }
  check(QTest::qWaitFor([&] { return find("QQuickItemDelegate", "name", "Ders 5.mp4") != nullptr; }, 3000), "Sağ tıkla yeniden adlandırıldı");
  QTest::qWait(400);
  const int before = backend.downloads()->rowCount();
  click("Bitenleri temizle");
  shot("22-temizle");
  click("Müzik (1)");
  check(QTest::qWaitFor([&] { return backend.downloads()->rowCount() == before - 1; }, 2000), "Yalnızca müzik bitenleri temizlendi");
  QTest::qWait(400);
  window->resize(window->minimumSize());
  shot("6-dar");
  return problems ? 2 : 0;
}
