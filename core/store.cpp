#include "store.h"

#include <fcntl.h>
#include <sqlite3.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <stdexcept>
#include <string>

namespace kepce {
namespace {

class Statement {
 public:
  Statement(sqlite3* db, const char* sql) : db_(db) {
    if (sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr) != SQLITE_OK) fail();
  }
  ~Statement() { sqlite3_finalize(stmt_); }
  Statement(const Statement&) = delete;

  Statement& bind(int64_t v) { return check(sqlite3_bind_int64(stmt_, ++index_, v)); }
  Statement& bind(const std::string& v) {
    return check(sqlite3_bind_text(stmt_, ++index_, v.data(), static_cast<int>(v.size()), SQLITE_TRANSIENT));
  }
  bool step() {
    const int rc = sqlite3_step(stmt_);
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) fail();
    return rc == SQLITE_ROW;
  }
  int64_t integer(int column) { return sqlite3_column_int64(stmt_, column); }
  std::string text(int column) {
    const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt_, column));
    return p ? std::string(p, static_cast<size_t>(sqlite3_column_bytes(stmt_, column))) : std::string();
  }

 private:
  Statement& check(int rc) {
    if (rc != SQLITE_OK) fail();
    return *this;
  }
  [[noreturn]] void fail() {
    const std::string message = sqlite3_errmsg(db_);
    sqlite3_finalize(stmt_);
    stmt_ = nullptr;
    throw std::runtime_error("veritabanı: " + message);
  }
  sqlite3* db_;
  sqlite3_stmt* stmt_ = nullptr;
  int index_ = 0;
};

constexpr const char* kSchema = R"sql(
  CREATE TABLE downloads(
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    url TEXT NOT NULL, dir TEXT NOT NULL, filename TEXT NOT NULL,
    cookie TEXT NOT NULL, referer TEXT NOT NULL, user_agent TEXT NOT NULL,
    connections INTEGER NOT NULL, final_path TEXT NOT NULL,
    state INTEGER NOT NULL, error INTEGER NOT NULL, http_status INTEGER NOT NULL,
    size INTEGER NOT NULL, resumable INTEGER NOT NULL,
    etag TEXT NOT NULL, last_modified TEXT NOT NULL);
  CREATE TABLE segments(
    download_id INTEGER NOT NULL REFERENCES downloads(id) ON DELETE CASCADE,
    begin INTEGER NOT NULL, end INTEGER NOT NULL, pos INTEGER NOT NULL,
    PRIMARY KEY(download_id, begin)) WITHOUT ROWID;
  ALTER TABLE downloads ADD COLUMN mime_type TEXT NOT NULL DEFAULT '';
  PRAGMA user_version = 2;
)sql";

}  // namespace

Store::Store(const std::filesystem::path& db) {
  if (db.has_parent_path()) std::filesystem::create_directories(db.parent_path());
  try {
    // Kilit ayrı dosyada: veritabanını ayrıca açıp kapatmak SQLite'ın kendi kilitlerini düşürür.
    lockFd_ = ::open((db.string() + ".lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lockFd_ < 0) throw std::runtime_error("veritabanı kilidi açılamadı");
    if (::flock(lockFd_, LOCK_EX | LOCK_NB) != 0) throw std::runtime_error("veritabanı başka bir Kepçe tarafından kullanılıyor");

    const int fd = ::open(db.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) throw std::runtime_error("veritabanı açılamadı: " + db.string());
    ::fchmod(fd, 0600);
    ::close(fd);

    if (sqlite3_open_v2(db.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK)
      throw std::runtime_error("veritabanı açılamadı: " + db.string());
    exec("PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL; PRAGMA secure_delete = ON; PRAGMA foreign_keys = ON;");
    int64_t version;
    {
      Statement q(db_, "PRAGMA user_version");
      q.step();
      version = q.integer(0);
    }
    if (version == 0) exec((std::string("BEGIN;") + kSchema + "COMMIT;").c_str());
    else if (version == 1)
      exec("BEGIN; ALTER TABLE downloads ADD COLUMN mime_type TEXT NOT NULL DEFAULT ''; PRAGMA user_version = 2; COMMIT;");
    else if (version != 2) throw std::runtime_error("veritabanı daha yeni bir Kepçe sürümüne ait");
  } catch (...) {
    sqlite3_close(db_);
    if (lockFd_ >= 0) ::close(lockFd_);
    throw;
  }
}

Store::~Store() {
  sqlite3_close(db_);
  ::close(lockFd_);
}

void Store::exec(const char* sql) {
  if (sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
    throw std::runtime_error(std::string("veritabanı: ") + sqlite3_errmsg(db_));
}

void Store::writeRow(const DownloadRecord& r, int64_t id) {
  const DownloadRequest& q = r.request;
  Statement(db_,
            "UPDATE downloads SET url=?, dir=?, filename=?, cookie=?, referer=?, user_agent=?, connections=?,"
            " final_path=?, state=?, error=?, http_status=?, size=?, resumable=?, etag=?, last_modified=?, mime_type=? WHERE id=?")
      .bind(q.url).bind(q.dir.string()).bind(q.filename)
      .bind(r.state == State::Finished ? std::string() : q.cookie)
      .bind(q.referer).bind(q.userAgent).bind(q.connections).bind(r.finalPath.string())
      .bind(static_cast<int64_t>(r.state)).bind(static_cast<int64_t>(r.error)).bind(r.httpStatus)
      .bind(r.size).bind(r.resumable).bind(r.etag).bind(r.lastModified).bind(r.mimeType).bind(id)
      .step();
  Statement(db_, "DELETE FROM segments WHERE download_id=?").bind(id).step();
  for (const Segment& s : r.segments)
    Statement(db_, "INSERT INTO segments SELECT ?,?,?,? WHERE EXISTS(SELECT 1 FROM downloads WHERE id=?)")
        .bind(id).bind(s.begin).bind(s.end).bind(s.pos).bind(id).step();
}

int64_t Store::insert(const DownloadRecord& r) {
  std::lock_guard lock(mutex_);
  exec("BEGIN IMMEDIATE");
  try {
    Statement(db_, "INSERT INTO downloads VALUES(NULL,'','','','','','',0,'',0,0,0,0,0,'','','')").step();
    const int64_t id = sqlite3_last_insert_rowid(db_);
    writeRow(r, id);
    exec("COMMIT");
    return id;
  } catch (...) {
    sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
    throw;
  }
}

void Store::save(const DownloadRecord& r) {
  std::lock_guard lock(mutex_);
  exec("BEGIN IMMEDIATE");
  try {
    writeRow(r, r.id);
    exec("COMMIT");
  } catch (...) {
    sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
    throw;
  }
  // Silinen çerezin eski kopyası WAL dosyasında kalmasın.
  if (r.state == State::Finished) exec("PRAGMA wal_checkpoint(TRUNCATE)");
}

void Store::remove(int64_t id) {
  std::lock_guard lock(mutex_);
  Statement(db_, "DELETE FROM downloads WHERE id=?").bind(id).step();
  exec("PRAGMA wal_checkpoint(TRUNCATE)");
}

int64_t Store::reserveId() {
  const int64_t id = insert({});
  remove(id);  // AUTOINCREMENT silinen numarayı yeniden vermez
  return id;
}

std::vector<DownloadRecord> Store::loadAll() {
  std::lock_guard lock(mutex_);
  std::vector<DownloadRecord> out;
  Statement q(db_,
              "SELECT id, url, dir, filename, cookie, referer, user_agent, connections, final_path, state, error,"
              " http_status, size, resumable, etag, last_modified, mime_type FROM downloads ORDER BY id");
  while (q.step()) {
    DownloadRecord r;
    r.id = q.integer(0);
    r.request = {q.text(1), q.text(2), q.text(3), q.text(4), q.text(5), q.text(6), static_cast<int>(q.integer(7))};
    r.finalPath = q.text(8);
    r.state = static_cast<State>(q.integer(9));
    r.error = static_cast<ErrorCode>(q.integer(10));
    r.httpStatus = static_cast<int>(q.integer(11));
    r.size = q.integer(12);
    r.resumable = q.integer(13) != 0;
    r.etag = q.text(14);
    r.lastModified = q.text(15);
    r.mimeType = q.text(16);
    Statement s(db_, "SELECT begin, end, pos FROM segments WHERE download_id=? ORDER BY begin");
    s.bind(r.id);
    while (s.step()) r.segments.push_back({s.integer(0), s.integer(1), s.integer(2)});
    out.push_back(std::move(r));
  }
  return out;
}

}  // namespace kepce
