#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTest>

#include "backend.h"
#include "server_fixture.h"

class TestVideo : public QObject {
  Q_OBJECT
  std::unique_ptr<QTemporaryDir> tmp_;
  std::unique_ptr<Backend> b_;
  void open() {
    b_ = std::make_unique<Backend>(tmp_->filePath("k.db"), tmp_->filePath("k.conf"));
    b_->setDownloadFolder(tmp_->filePath("in"));
  }
  QVariant row(int r, int role) const { return b_->downloads()->index(r, 0).data(role); }
  QString state(int r = 0) const { return row(r, DownloadModel::StateRole).toString(); }
  QString detail(int r = 0) const { return row(r, DownloadModel::DetailRole).toString(); }
  qint64 id(int r = 0) const { return row(r, DownloadModel::IdRole).toLongLong(); }
  QStringList calls() const {
    QFile f(tmp_->filePath("log"));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts) : QStringList();
  }
  QStringList leftovers() const {
    return QDir(tmp_->filePath("in/Video")).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
  }

 private slots:
  void init() {
    tmp_ = std::make_unique<QTemporaryDir>();
    qunsetenv("KEPCE_YTDLP_RELEASES");
    qputenv("KEPCE_YTDLP", FAKE_YTDLP);
    qputenv("FAKE_LOG", tmp_->filePath("log").toUtf8());
    open();
  }
  void cleanup() { b_.reset(); }

  void downloadsVideo() {
    QSignalSpy done(b_.get(), &Backend::downloadFinished);
    QCOMPARE(b_->addVideo("https://video.test/izle?v=1", "Sayfa başlığı", "720"), QString());
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), QString("Sayfa başlığı"));
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), QString("Örnek ⧸ video.mp4"));
    QVERIFY(QFile::exists(tmp_->filePath("in/Video/Örnek ⧸ video.mp4")));
    QCOMPARE(leftovers(), QStringList());
    QVERIFY(calls()[0].contains("height<=720"));
    QVERIFY(calls()[0].contains("--ignore-config"));
    QVERIFY(row(0, DownloadModel::VideoRole).toBool());
  }
  void audioGoesToMusic() {
    b_->addVideo("https://video.test/1", "", "audio");
    QTRY_VERIFY(QFile::exists(tmp_->filePath("in/Müzik/Örnek ⧸ video.mp3")));
  }
  void sameTitleDoesNotOverwrite() {
    b_->addVideo("https://video.test/1", "", "best");
    b_->addVideo("https://video.test/2", "", "best");
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    QVERIFY(QFile::exists(tmp_->filePath("in/Video/Örnek ⧸ video (1).mp4")));
  }
  void progressIsMonotonic() {
    b_->addVideo("https://video.test/yavas", "", "best");
    double last = 0;
    QTRY_VERIFY(row(0, DownloadModel::ProgressRole).toDouble() > 0);
    QElapsedTimer t;
    t.start();
    while (state() != "done" && t.elapsed() < 9000) {
      QTest::qWait(50);
      const double now = row(0, DownloadModel::ProgressRole).toDouble();
      QVERIFY2(now >= last, qPrintable(QString("%1 < %2").arg(now).arg(last)));
      last = now;
    }
    QCOMPARE(state(), "done");
  }
  void pauseAndResume() {
    b_->addVideo("https://video.test/yavas", "", "best");
    QTRY_VERIFY(row(0, DownloadModel::ProgressRole).toDouble() > 0.1);
    b_->pause(id());
    QCOMPARE(state(), "paused");
    const auto before = row(0, DownloadModel::ProgressRole).toDouble();
    QTest::qWait(700);
    QCOMPARE(row(0, DownloadModel::ProgressRole).toDouble(), before);
    b_->resume(id());
    QTRY_COMPARE_WITH_TIMEOUT(state(), "done", 8000);
    QFile f(tmp_->filePath("in/Video/Örnek ⧸ video.mp4"));
    QCOMPARE(f.size(), 1000);
  }
  void continuesAfterReopening() {
    b_->addVideo("https://video.test/yavas", "", "best");
    QTRY_VERIFY(row(0, DownloadModel::ProgressRole).toDouble() > 0.1);
    b_.reset();
    open();
    QCOMPARE(b_->downloads()->rowCount(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(state(), "done", 8000);
  }
  void removeCleansUp() {
    b_->addVideo("https://video.test/yavas", "", "best");
    QTRY_VERIFY(!leftovers().isEmpty());
    b_->remove(id(), false);
    QCOMPARE(leftovers(), QStringList());
    QCOMPARE(b_->downloads()->rowCount(), 0);
  }
  void errorsAreExplained_data() {
    QTest::addColumn<QString>("word");
    QTest::addColumn<QString>("text");
    QTest::newRow("drm") << "drm" << "kopya korumalı";
    QTest::newRow("desteksiz") << "desteksiz" << "bulunamadı";
    QTest::newRow("giriş") << "giris" << "giriş";
    QTest::newRow("ağ") << "ag" << "Bağlantı";
  }
  void errorsAreExplained() {
    QFETCH(QString, word);
    QFETCH(QString, text);
    b_->addVideo("https://video.test/" + word, "", "best");
    QTRY_COMPARE(state(), "error");
    QVERIFY2(detail().contains(text), qPrintable(detail()));
    QCOMPARE(row(0, DownloadModel::FixRole).toString(), "retry");
  }
  void missingProgramIsExplained() {
    qputenv("KEPCE_YTDLP", "/yok/yt-dlp");
    b_->addVideo("https://video.test/1", "", "best");
    QTRY_COMPARE(state(), "error");
    QVERIFY(detail().contains("yt-dlp"));
  }
  void runsTwoAtATimeAndSharesLimit() {
    b_->setRateLimit(900000);
    for (const char* u : {"https://video.test/1yavas", "https://video.test/2yavas", "https://video.test/3yavas"})
      b_->addVideo(u, "", "best");
    QTRY_COMPARE(b_->counts()["active"].toInt(), 2);
    QCOMPARE(b_->counts()["waiting"].toInt(), 1);
    QTRY_VERIFY(!calls().isEmpty() && calls().last().contains("--limit-rate\t450000"));
  }
  void mixesWithFilesNewestFirst() {
    TestServer server;
    b_->add(QString::fromStdString(server.url("size=10")), "dosya");
    b_->addVideo("https://video.test/1", "video", "best");
    b_->add(QString::fromStdString(server.url("size=10&x=1")), "dosya2");
    QTRY_COMPARE(b_->counts()["done"].toInt(), 3);
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), "dosya2");
    QCOMPARE(row(2, DownloadModel::NameRole).toString(), "dosya");
  }
  void badInput() {
    QVERIFY(!b_->addVideo("--exec=rm", "", "best").isEmpty());
    QVERIFY(!b_->addVideo("https://video.test/1", "", "8k").isEmpty());
    QCOMPARE(b_->addVideo("https://video.test/yavas", "", "best"), QString());
    QCOMPARE(b_->addVideo("https://video.test/yavas", "", "best"), QString());
    QCOMPARE(b_->downloads()->rowCount(), 1);
  }
  void triesCapturedStreamFirstThenPage() {
    VideoRequest r;
    r.url = "https://site.test/izle";
    r.title = "Film: 1/2 %100";
    r.quality = "best";
    r.media = "https://cdn.test/master.m3u8";
    r.referer = "https://site.test/izle";
    r.userAgent = "Zen";
    r.cookies = QJsonArray{QJsonObject{{"domain", ".site.test"}, {"path", "/"}, {"secure", true}, {"expires", 5}, {"name", "o"}, {"value", "gizli"}},
                           QJsonObject{{"domain", "x\ty"}, {"name", "bozuk"}}};
    QCOMPARE(b_->addVideo(r), QString());
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    const QString call = calls().at(0);
    QVERIFY(call.endsWith("https://cdn.test/master.m3u8"));
    QVERIFY(call.contains("Referer:https://site.test/izle") && call.contains("Origin:https://site.test"));
    QVERIFY(call.contains("--cookies"));
    QCOMPARE(QDir(tmp_->path()).entryList({"cerez-*"}).size(), 0);  // iş bitince çerez silinir
    QFile saved(tmp_->filePath("videolar.json"));
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QVERIFY(!saved.readAll().contains("gizli"));
  }
  void cookiesArePrivateWhileRunning() {
    VideoRequest r;
    r.url = "https://site.test/yavas";
    r.quality = "best";
    r.cookies = QJsonArray{QJsonObject{{"domain", "site.test"}, {"name", "o"}, {"value", "gizli"}}, QJsonObject{{"domain", "x\ty"}, {"name", "bozuk"}}};
    b_->addVideo(r);
    const QStringList files = QDir(tmp_->path()).entryList({"cerez-*"});
    QCOMPARE(files.size(), 1);
    QFile f(tmp_->filePath(files[0]));
#ifndef _WIN32  // Windows'ta kullanıcı klasörü zaten başkalarına kapalıdır
    QCOMPARE(f.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
#endif
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), "# Netscape HTTP Cookie File\nsite.test\tFALSE\t/\tFALSE\t0\to\tgizli\n");
    f.close();
    QTRY_COMPARE(state(), "active");
    b_->remove(id(), false);
    QCOMPARE(QDir(tmp_->path()).entryList({"cerez-*"}).size(), 0);
  }
  void fallsBackToPage() {
    VideoRequest r;
    r.url = "https://site.test/izle";
    r.quality = "best";
    r.media = "https://cdn.test/desteksiz";
    b_->addVideo(r);
    QTRY_COMPARE(b_->counts()["done"].toInt(), 1);
    QCOMPARE(calls().size(), 2);
    QVERIFY(calls()[1].endsWith("https://site.test/izle"));
  }
  void protectedStreamIsNotRetried() {
    VideoRequest r;
    r.url = "https://site.test/izle";
    r.quality = "best";
    r.media = "https://cdn.test/drm";
    b_->addVideo(r);
    QTRY_COMPARE(state(), "error");
    QCOMPARE(calls().size(), 1);
    QVERIFY(detail().contains("kopya korumalı"));
  }
  void parsesTimes() {
    QCOMPARE(Backend::parseTime("12:30"), 750);
    QCOMPARE(Backend::parseTime("1:02:03"), 3723);
    QCOMPARE(Backend::parseTime(" 90 "), 90);
    for (const char* bad : {"", "12:70", "1:75:00", "abc", "-5", "1:2:3:4", "12.30"}) QCOMPARE(Backend::parseTime(bad), -1);
  }
  void downloadsOnlyTheClip() {
    QCOMPARE(b_->addVideo("https://video.test/1", "", "best", "now", "12:30", "15:00"), QString());
    QTRY_COMPARE(state(), "done");
    const QString call = calls().at(0);
    QVERIFY(call.contains("--download-sections\t*750-900\t--force-keyframes-at-cuts"));
    QVERIFY(call.contains("(12.30-15.00).%(ext)s"));
  }
  void clipCanRunToTheEnd() {
    b_->addVideo("https://video.test/1", "", "audio", "now", "1:00:05", "");
    QTRY_COMPARE(state(), "done");
    QVERIFY(calls().at(0).contains("*3605-inf"));
    QVERIFY(calls().at(0).contains("(1.00.05-son)"));
  }
  void badClipIsRefused() {
    QVERIFY(b_->addVideo("https://video.test/1", "", "best", "now", "15:00", "12:30").contains("sonra"));
    QVERIFY(b_->addVideo("https://video.test/1", "", "best", "now", "5", "0").contains("sonra"));
    QVERIFY(b_->addVideo("https://video.test/1", "", "best", "now", "abc", "").contains("12:30"));
    QCOMPARE(b_->counts()["all"].toInt(), 0);
  }
  void emptyClipIsAnError() {
    b_->addVideo("https://video.test/disinda", "", "best", "now", "50:00", "51:00");
    QTRY_COMPARE(state(), "error");
    QVERIFY(detail().contains(QString("dışında")));
    QCOMPARE(QDir(tmp_->filePath("in")).entryList(QDir::Files | QDir::Hidden, QDir::Name).size(), 0);
  }
  void serverWithoutSeekingIsExplained() {
    b_->addVideo("https://video.test/atlamasiz", "", "best", "now", "0:10", "0:20");
    QTRY_COMPARE(state(), "error");
    QVERIFY(detail().contains(QString("bölüm indirmeye izin vermiyor")));
  }
  void differentClipsAreDifferentDownloads() {
    b_->addVideo("https://video.test/yavas", "", "best", "now", "0:10", "0:20");
    b_->addVideo("https://video.test/yavas", "", "best", "now", "0:30", "0:40");
    b_->addVideo("https://video.test/yavas", "", "best", "now", "0:10", "0:20");
    QCOMPARE(b_->counts()["all"].toInt(), 2);
  }
  void clipSurvivesRestart() {
    b_->addVideo("https://video.test/yavas", "", "best", "later", "0:10", "0:20");
    b_.reset();
    open();
    b_->resume(id());
    QTRY_COMPARE(calls().size(), 1);
    QVERIFY(calls().at(0).contains("*10-20"));
  }
  QString streams() const {
    QProcess p;
    p.start("ffprobe", {"-v", "error", "-show_entries", "stream=codec_type", "-of", "csv=p=0",
                        QDir(tmp_->filePath("in/Video")).entryInfoList(QDir::Files).value(0).filePath()});
    p.waitForFinished();
    return QString::fromUtf8(p.readAllStandardOutput()).simplified().remove(',');
  }
  void missingSoundIsAdded() {
    b_->addVideo("https://video.test/sessiz", "", "720");
    QTRY_COMPARE(state(), "done");
    QCOMPARE(streams(), QString("video audio"));
    QCOMPARE(calls().size(), 2);
    QCOMPARE(leftovers(), QStringList());
    QCOMPARE(QDir(tmp_->filePath("in/Video")).entryList(QDir::Files).size(), 1);
  }
  void slowComputerStillGetsSound() {
#ifdef _WIN32
    QSKIP("Yavaş ffprobe taklidi bir kabuk betiğidir.");
#endif
    const QByteArray path = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
    QVERIFY(QDir().mkpath(tmp_->filePath("yavas")));
    QFile slow(tmp_->filePath("yavas/ffprobe"));
    QVERIFY(slow.open(QIODevice::WriteOnly));
    slow.write("#!/bin/sh\nsleep 6\nexec " + QStandardPaths::findExecutable("ffprobe").toUtf8() + " \"$@\"\n");
    slow.close();
    QVERIFY(slow.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    qputenv("PATH", tmp_->filePath("yavas").toUtf8() + ":" + path);
    b_->addVideo("https://video.test/sessiz", "", "720");
    QTRY_COMPARE_WITH_TIMEOUT(state(), "done", 40000);
    QCOMPARE(streams(), QString("video audio"));
  }
  QString audioLanguage() const {
    QProcess p;
    p.start("ffprobe", {"-v", "error", "-select_streams", "a", "-show_entries", "stream_tags=language", "-of", "csv=p=0",
                        QDir(tmp_->filePath("in/Video")).entryInfoList(QDir::Files).value(0).filePath()});
    p.waitForFinished();
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
  }
  VideoRequest stream(const QString& media, const QStringList& others = {}) const {
    VideoRequest r;
    r.url = "https://video.test/desteksiz";
    r.title = "Film";
    r.quality = "best";
    r.media = "https://cdn.test/hls/" + media;
    for (const QString& o : others) r.others << "https://cdn.test/hls/" + o;
    return r;
  }
  void soundListIsNotTakenForVideo() {
    QCOMPARE(b_->addVideo(stream("s", {"g"})), QString());  // önce ses listesi, sonra görüntü listesi
    QTRY_VERIFY(state() == "done" || state() == "error");
    QCOMPARE(streams(), QString("video audio"));
    QCOMPARE(leftovers(), QStringList());
  }
  void soundComesFromOtherList() {
    QCOMPARE(b_->addVideo(stream("g", {"s"})), QString());
    QTRY_VERIFY(state() == "done" || state() == "error");
    QCOMPARE(streams(), QString("video audio"));
  }
  void onlySoundIsAnError() {
    QCOMPARE(b_->addVideo(stream("s")), QString());
    QTRY_VERIFY(state() == "done" || state() == "error");
    QCOMPARE(state(), "error");
    QVERIFY2(detail().contains("Yalnızca ses"), qPrintable(detail()));
  }
  void chosenSoundReplacesEmbeddedOne() {
    VideoRequest r = stream("gs-ek");
    r.audioTrack = "English";
    QCOMPARE(b_->addVideo(r), QString());
    QTRY_VERIFY(state() == "done" || state() == "error");
    QCOMPARE(streams(), QString("video audio"));
    QCOMPARE(audioLanguage(), QString("eng"));
  }
  void embeddedSoundIsKeptWhenChosen() {
    VideoRequest r = stream("gs-ek");
    r.audioTrack = "Türkçe";
    r.audioEmbedded = true;
    QCOMPARE(b_->addVideo(r), QString());
    QTRY_VERIFY(state() == "done" || state() == "error");
    QCOMPARE(audioLanguage(), QString("tur"));
    QCOMPARE(calls().size(), 1);
  }
  void chosenLanguageIsKept() {
    VideoRequest r;
    r.url = "https://video.test/izle";
    r.media = "https://cdn.test/sessiz.m3u8";
    r.title = "Sessiz ⧸ video";
    r.quality = "best";
    r.audioTrack = "English [Original]";
    r.subtitle = "WEBVTT\n\n00:00:00.100 --> 00:00:00.900\nMerhaba\n";
    r.subtitleLang = "tr-TR";
    QCOMPARE(b_->addVideo(r), QString());
    QTRY_COMPARE(state(), "done");
    QVERIFY(calls().at(1).contains("-f\tba[format_note=\"English [Original]\"]/ba[language=\"English [Original]\"]/ba\t"));
    const QString file = QDir(tmp_->filePath("in/Video")).entryInfoList(QDir::Files).at(0).filePath();
    QProcess p;
    p.start("ffprobe", {"-v", "error", "-show_entries", "stream=codec_type:stream_tags=language:stream_disposition=default", "-of", "csv=p=0", file});
    p.waitForFinished();
    const QString streams = QString::fromUtf8(p.readAllStandardOutput());
    QVERIFY2(streams.contains("audio") && streams.contains("subtitle,1,tur"), qPrintable(streams));
    b_->remove(id(), false);
    QCOMPARE(QDir(tmp_->path()).entryList({"altyazi-*"}).size(), 0);
  }
  void trulySilentVideoIsKept() {
    b_->addVideo("https://video.test/sessizyok", "", "best");
    QTRY_COMPARE(state(), "done");
    QCOMPARE(streams(), QString("video"));
  }
  void failedSoundIsNotHidden() {
    b_->addVideo("https://video.test/sessizkopuk", "", "best");
    QTRY_COMPARE(state(), "error");
    QVERIFY2(detail().contains("sesi"), qPrintable(detail()));
    QVERIFY(!leftovers().isEmpty());  // görüntü yeniden inmesin
  }
  void wrongFirstEstimateIsCorrected() {
    b_->addVideo("https://video.test/tahminyavas", "", "best");
    QTRY_VERIFY(row(0, DownloadModel::ProgressRole).toDouble() > 0.5);
    QCOMPARE(state(), "active");
  }
  // Güncellenebilir, eski bir yt-dlp kurar.
  void oldTool(TestServer& server, const char* update) {
    b_.reset();
    const QString tool = tmp_->filePath(QFileInfo(FAKE_YTDLP).fileName());
    QVERIFY(QFile::copy(FAKE_YTDLP, tool));
    QFile version(tmp_->filePath("surum")), release(tmp_->filePath("yayin.json"));
    QVERIFY(version.open(QIODevice::WriteOnly) && release.open(QIODevice::WriteOnly));
    version.write("2026.12.12");
    release.write(R"({"tag_name":"2027.01.05","assets":[{"name":"yt-dlp","size":1},{"name":"yt-dlp.exe","size":23400000}]})");
    qputenv("KEPCE_YTDLP", tool.toUtf8());
    qputenv("FAKE_VERSION", version.fileName().toUtf8());
    qputenv("FAKE_UPDATE", update);
    qputenv("KEPCE_YTDLP_RELEASES", QByteArray::fromStdString(server.url("file=" + release.fileName().toStdString())));
    version.close();
    release.close();
    open();
  }
  QString fix() const { return row(0, DownloadModel::FixRole).toString(); }
  void outdatedToolIsUpdatedOnRequest() {
    TestServer server;
    oldTool(server, "ok");
    b_->addVideo("https://video.test/eskimis", "", "best");
    QTRY_COMPARE(fix(), "update");
    QCOMPARE(b_->updateLabel(), QString("Güncelle (23 MB)"));
    QVERIFY(detail().contains("eskimiş"));
    QCOMPARE(b_->updateAndRetry(id()), QString());
    QVERIFY(b_->updating());
    b_->addVideo("https://video.test/2", "", "best");
    QCOMPARE(state(), "queued");  // güncelleme sürerken yeni video başlamaz
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    QCOMPARE(b_->updateLabel(), QString());
    QVERIFY(!QFile::exists(qEnvironmentVariable("KEPCE_YTDLP") + ".eski"));
  }
  void brokenUpdateIsRolledBack_data() {
    QTest::addColumn<QByteArray>("mode");
    QTest::newRow("dosya bozuk") << QByteArray("bozuk");
    QTest::newRow("internet yok") << QByteArray("ag");
  }
  void brokenUpdateIsRolledBack() {
    QFETCH(QByteArray, mode);
    TestServer server;
    oldTool(server, mode.constData());
    QSignalSpy finished(b_.get(), &Backend::updateFinished);
    b_->addVideo("https://video.test/eskimis", "", "best");
    QTRY_COMPARE(fix(), "update");
    b_->updateAndRetry(id());
    QTRY_COMPARE(finished.size(), 1);
    QVERIFY(finished[0][0].toString().contains("eski sürüm duruyor"));
    QCOMPARE(fix(), "update");
    b_->addVideo("https://video.test/2", "", "best");
    QTRY_COMPARE(state(), "done");  // eski sürüm çalışıyor
  }
  void doesNotUpdateWhileDownloading() {
    TestServer server;
    oldTool(server, "ok");
    b_->addVideo("https://video.test/eskimis", "", "best");
    QTRY_COMPARE(fix(), "update");
    b_->addVideo("https://video.test/yavas", "", "best");
    QTRY_COMPARE(state(), "active");
    QVERIFY(b_->updateAndRetry(id(1)).contains("bitmesini bekle"));
    QVERIFY(!b_->updating());
  }
  void updatesByItselfOnlyWhenAsked() {
    TestServer server;
    oldTool(server, "ok");
    QVERIFY(!b_->autoUpdate());
    b_->addVideo("https://video.test/1", "", "best");
    QTRY_COMPARE(state(), "done");
    QCOMPARE(server.log().size(), 0);  // istenmeden internete sorulmaz
    b_->setAutoUpdate(true);
    QTRY_VERIFY(QFile::exists(tmp_->filePath("surum")) && [&] {
      QFile f(tmp_->filePath("surum"));
      return f.open(QIODevice::ReadOnly) && f.readAll() == "2027.01.05";
    }());
  }
  void currentToolKeepsSpecificReason() {
    TestServer server;
    oldTool(server, "ok");
    QFile version(tmp_->filePath("surum"));
    QVERIFY(version.open(QIODevice::WriteOnly));
    version.write("2027.01.05");  // zaten güncel
    version.close();
    b_->addVideo("https://video.test/desteksiz", "", "best");
    QTRY_COMPARE(state(), "error");
    QTRY_VERIFY(!server.log().isEmpty());
    QTest::qWait(500);
    QCOMPARE(fix(), "retry");
    QVERIFY2(detail().contains("bulunamadı"), qPrintable(detail()));
  }
  void loginErrorDoesNotSuggestUpdate() {
    TestServer server;
    oldTool(server, "ok");
    b_->addVideo("https://video.test/giris", "", "best");
    QTRY_COMPARE(state(), "error");
    QTest::qWait(300);
    QCOMPARE(fix(), "retry");
    QCOMPARE(server.log().size(), 0);
  }
  void outputEncodingIsFixed() {
    b_->addVideo("https://video.test/1", "", "best", "now");
    QTRY_COMPARE(state(), "done");
    QVERIFY(calls().at(0).contains("--encoding\tutf-8"));
  }
  void subtitlesOnly() {
    QCOMPARE(b_->addVideo("https://video.test/1", "", "subs", "now"), QString());
    QTRY_COMPARE(state(), "done");
    QVERIFY(calls().at(0).contains("--skip-download") && calls().at(0).contains("--convert-subs\tsrt"));
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), QString("Örnek video.tr.srt"));
    QCOMPARE(QDir(tmp_->filePath("in/Video")).entryList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot).size(), 2);
  }
  void oneSubtitleLanguageIsEnough() {
    b_->addVideo("https://video.test/ingilizce", "", "subs", "now");
    QTRY_COMPARE(state(), "done");
    QCOMPARE(row(0, DownloadModel::NameRole).toString(), QString("Örnek video.en.srt"));
  }
  void missingSubtitlesAreExplained() {
    b_->addVideo("https://video.test/altyazisiz", "", "subs", "now");
    QTRY_COMPARE(state(), "error");
    QVERIFY(detail().contains(QString("altyazı yok")));
  }
  void recognisesPlaylists() {
    QVERIFY(b_->isPlaylist("https://www.youtube.com/playlist?list=PL1") && b_->isOnlyPlaylist("https://www.youtube.com/playlist?list=PL1"));
    QVERIFY(b_->isPlaylist("https://www.youtube.com/watch?v=a&list=PL1") && !b_->isOnlyPlaylist("https://www.youtube.com/watch?v=a&list=PL1"));
    QVERIFY(b_->isPlaylist("https://soundcloud.com/biri/sets/album"));
    for (const char* no : {"https://www.youtube.com/watch?v=a", "https://www.youtube.com/watch?v=a&list=RDa", "https://ornek.com/playlist?list=1", ""})
      QVERIFY2(!b_->isPlaylist(no), no);
  }
  void readsAndDownloadsPlaylist() {
    b_->readPlaylist("https://www.youtube.com/playlist?list=PL1");
    QVERIFY(b_->playlist()->loading());
    QTRY_VERIFY(!b_->playlist()->loading());
    QCOMPARE(b_->playlist()->error(), QString());
    QCOMPARE(b_->playlist()->entries().size(), 3);  // gizli video ve http olmayan adres elenir
    QCOMPARE(b_->addPlaylist({true, false, true}, "best", "now"), QString());
    QCOMPARE(b_->counts()["all"].toInt(), 2);
    QTRY_COMPARE(b_->counts()["done"].toInt(), 2);
    const QString all = calls().join("\n");
    QVERIFY(all.contains("/01 - %(title)") && all.contains("/03 - %(title)") && !all.contains("/02 - "));
    QCOMPARE(QDir(tmp_->filePath("in/Video")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    QCOMPARE(QDir(tmp_->filePath("in")).entryList(QDir::Files).size(), 0);
  }
  void playlistErrorsAreExplained() {
    b_->readPlaylist("https://www.youtube.com/playlist?list=ag");
    QTRY_VERIFY(!b_->playlist()->loading());
    QVERIFY(b_->playlist()->error().contains(QString("Bağlantı")));
    b_->playlist()->parse("{}");
    QVERIFY(b_->playlist()->error().contains("bulunamad"));
  }
  void knowsVideoPages() {
    QVERIFY(b_->isVideoPage("https://www.youtube.com/watch?v=x"));
    QVERIFY(b_->isVideoPage("https://youtu.be/x"));
    QVERIFY(!b_->isVideoPage("https://notyoutube.com/x"));
    QVERIFY(!b_->isVideoPage("https://a.b/film.mp4"));
  }
};
QTEST_MAIN(TestVideo)
#include "test_video.moc"
