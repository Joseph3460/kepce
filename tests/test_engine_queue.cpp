#include <sqlite3.h>

#include "category.h"
#include "engine_fixture.h"
#include "store.h"
using namespace kepce;

class TestEngineQueue : public QObject {
  Q_OBJECT
  static int count(const EngineBox& b, State s) {
    int n = 0;
    for (const auto& i : b.engine->list()) n += i.state == s;
    return n;
  }

 private slots:
  void runsAtMostMaxActive() {
    TestServer s;
    EngineBox b;
    b.engine->setMaxActive(2);
    std::vector<int64_t> ids;
    for (int i = 0; i < 5; ++i) ids.push_back(b.add(s.url("size=300000&rate=600000&seed=" + std::to_string(i)), 1));
    QVERIFY(b.until([&] { return count(b, State::Downloading) == 2; }));
    QCOMPARE(count(b, State::Queued), 3);
    QCOMPARE(b.info(ids[0]).state, State::Downloading);
    int most = 0;
    QVERIFY(b.until([&] {
      most = std::max(most, count(b, State::Downloading));
      return count(b, State::Finished) == 5;
    }));
    QVERIFY(most <= 2);
  }
  void pausingFreesASlot() {
    TestServer s;
    EngineBox b;
    b.engine->setMaxActive(1);
    const auto x = b.add(s.url("size=8388608&rate=100000"));
    const auto y = b.add(s.url("size=8388608&rate=100000&x=1"));
    const auto z = b.add(s.url("size=1000"));
    b.engine->pause(y);  // sırada beklerken de duraklatılabilir
    QVERIFY(b.reaches(y, State::Paused));
    QCOMPARE(b.info(z).state, State::Queued);
    b.engine->pause(x);
    QVERIFY(b.reaches(z, State::Finished));
    QCOMPARE(b.info(y).state, State::Paused);
  }
  void raisingLimitStartsWaiting() {
    TestServer s;
    EngineBox b;
    b.engine->setMaxActive(1);
    b.add(s.url("size=8388608&rate=100000"));
    const auto y = b.add(s.url("size=8388608&rate=100000&x=1"));
    QTest::qWait(150);
    QCOMPARE(b.info(y).state, State::Queued);
    b.engine->setMaxActive(3);
    QVERIFY(b.reaches(y, State::Downloading));
  }
  void queueSurvivesRestart() {
    TestServer s;
    EngineBox b;
    b.engine->setMaxActive(1);
    b.add(s.url("size=2097152&rate=300000"), 1);
    const auto y = b.add(s.url("size=1000"));
    QTest::qWait(150);
    b.engine.reset();
    s.set("rate=0");
    b.start();
    QTest::qWait(150);
    QCOMPARE(b.info(y).state, State::Queued);
    b.engine->resumeInterrupted();
    QVERIFY(b.until([&] { return count(b, State::Finished) == 2; }));
  }
  void namesAreKnownEarly() {
    TestServer s;
    EngineBox b;
    const auto id = b.add("http://127.0.0.1:1/yol/ders%20kayd%C4%B1.mp4");
    QCOMPARE(b.info(id).name, std::string("ders kaydı.mp4"));
  }
  void choosesFolderAfterNameIsKnown() {
    TestServer s;
    EngineBox b;
    b.engine.reset();
    EngineOptions o;
    o.dbPath = b.tmp.filePath("db/k.db").toStdString();
    o.chooseDir = [&](const std::string& name, const std::string& mime, const kepce::DownloadRequest&) {
      return b.out() / categoryName(categoryOf(name, mime));
    };
    b.engine = std::make_unique<Engine>(o);
    DownloadRequest r;
    r.url = s.url("size=10&cd=attachment;%20filename=a.pdf");
    const auto id = b.engine->add(r);
    r.url = s.url("size=10&cd=attachment;%20filename=film&type=video/mp4");
    const auto film = b.engine->add(r);
    QVERIFY(b.reaches(id, State::Finished));
    QVERIFY(b.reaches(film, State::Finished));
    QVERIFY(b.info(id).finalPath == b.out() / "Belge" / "a.pdf");
    QVERIFY(b.info(film).finalPath == b.out() / "Video" / "film");
    QCOMPARE(b.info(film).mimeType, std::string("video/mp4"));
  }
  void opensVersionOneDatabase() {
    QTemporaryDir d;
    const std::string path = d.filePath("k.db").toStdString();
    sqlite3* db = nullptr;
    sqlite3_open(path.c_str(), &db);
    const char* old =
        "CREATE TABLE downloads(id INTEGER PRIMARY KEY AUTOINCREMENT, url TEXT NOT NULL, dir TEXT NOT NULL,"
        " filename TEXT NOT NULL, cookie TEXT NOT NULL, referer TEXT NOT NULL, user_agent TEXT NOT NULL,"
        " connections INTEGER NOT NULL, final_path TEXT NOT NULL, state INTEGER NOT NULL, error INTEGER NOT NULL,"
        " http_status INTEGER NOT NULL, size INTEGER NOT NULL, resumable INTEGER NOT NULL, etag TEXT NOT NULL,"
        " last_modified TEXT NOT NULL);"
        "CREATE TABLE segments(download_id INTEGER NOT NULL REFERENCES downloads(id) ON DELETE CASCADE,"
        " begin INTEGER NOT NULL, end INTEGER NOT NULL, pos INTEGER NOT NULL, PRIMARY KEY(download_id, begin)) WITHOUT ROWID;"
        "INSERT INTO downloads VALUES(7,'http://a/b','/tmp','','','','',8,'/tmp/b',3,0,0,100,1,'','');"
        "INSERT INTO segments VALUES(7,0,100,40); PRAGMA user_version = 1;";
    QCOMPARE(sqlite3_exec(db, old, nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(db);
    for (int i = 0; i < 2; ++i) {
      Store store(path);
      const auto all = store.loadAll();
      QCOMPARE(all.size(), 1u);
      QCOMPARE(all[0].segments.size(), 1u);
      QCOMPARE(all[0].mimeType, std::string());
    }
  }
};
QTEST_GUILESS_MAIN(TestEngineQueue)
#include "test_engine_queue.moc"
