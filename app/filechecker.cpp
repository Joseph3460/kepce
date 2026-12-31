#include "filechecker.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QRegularExpression>
#ifndef _WIN32
#include <unistd.h>
#endif

FileChecker::~FileChecker() {
  if (tool_) tool_->disconnect(this);
  stop();
}

QString FileChecker::fileName() const { return QFileInfo(path_).fileName(); }

void FileChecker::stop() {
  if (worker_.joinable()) {
    worker_.request_stop();
    worker_.join();
  }
  if (tool_) {
    tool_->disconnect(this);
    tool_->kill();
    tool_->waitForFinished(1000);
    tool_.reset();
  }
  hashing_ = false;
}

QString FileChecker::start(const QString& path) {
  stop();
  path_ = path;
  verdict_.clear();
  hashes_.clear();
  progress_ = 0;
  if (!QFileInfo(path).isFile()) {
    emit changed();
    return "Dosya yerinde değil; taşınmış veya silinmiş olabilir.";
  }
  startHashing();
  startTool();
  emit changed();
  return {};
}

void FileChecker::startHashing() {
  hashing_ = true;
  worker_ = std::jthread([this, path = path_](std::stop_token stop) {
    using H = QCryptographicHash;
    H md5(H::Md5), sha1(H::Sha1), sha256(H::Sha256), sha512(H::Sha512);
    QFile f(path);
    bool ok = f.open(QIODevice::ReadOnly);
    const qint64 size = f.size();
    qint64 done = 0;
    int percent = 0;
    QByteArray buffer(1 << 20, Qt::Uninitialized);
    while (ok && !stop.stop_requested()) {
      const qint64 n = f.read(buffer.data(), buffer.size());
      if (n < 0) ok = false;
      if (n <= 0) break;
      const QByteArrayView part(buffer.constData(), n);
      for (H* h : {&md5, &sha1, &sha256, &sha512}) h->addData(part);
      done += n;
      if (const int now = size > 0 ? static_cast<int>(100 * done / size) : 100; now != percent) {
        percent = now;
        QMetaObject::invokeMethod(this, [this, now, path] {
          if (path != path_ || !hashing_) return;
          progress_ = now / 100.0;
          emit changed();
        }, Qt::QueuedConnection);
      }
    }
    if (stop.stop_requested()) return;
    QMap<int, QVariant> hashes;
    if (ok)
      for (H* h : {&md5, &sha1, &sha256, &sha512}) {
        const QString hex = QString::fromLatin1(h->result().toHex());
        hashes[static_cast<int>(hex.size())] = hex;
      }
    QMetaObject::invokeMethod(this, [this, ok, hashes, path] {
      if (path != path_ || !hashing_) return;
      hashing_ = false;
      hashes_ = hashes;
      if (!ok) verdict_ = "bad";  // diskten okunamıyor
      emit changed();
    }, Qt::QueuedConnection);
  });
}

void FileChecker::startTool() {
  const QString name = path_.toLower(), mime = QMimeDatabase().mimeTypeForFile(path_).name();
  const auto ends = [&](std::initializer_list<const char*> list) {
    return std::ranges::any_of(list, [&](const char* e) { return name.endsWith(QLatin1String(e)); });
  };
  QString exe;
  QStringList args;
  // gzip'in sağlama toplamını bsdtar denetlemez; sıkıştırıcıların kendi denetimi daha güvenilir.
  if (ends({".gz", ".tgz"})) exe = "gzip", args = {"-t", "--", path_};
  else if (ends({".xz", ".txz"})) exe = "xz", args = {"-t", "--", path_};
  else if (ends({".bz2", ".tbz2"})) exe = "bzip2", args = {"-t", "--", path_};
  else if (ends({".zst"})) exe = "zstd", args = {"-t", "-q", "--", path_};
  else if (ends({".zip", ".7z", ".rar", ".cab", ".jar", ".apk", ".cbz", ".epub", ".docx", ".xlsx", ".pptx", ".odt"})) exe = "bsdtar", args = {"-xOf", path_};
  else if (mime.startsWith("video/")) exe = "ffmpeg", args = {"-nostdin", "-v", "error", "-i", "file:" + path_, "-map", "0:v?", "-map", "0:a?", "-c", "copy", "-f", "null", "-"};
  else if (mime.startsWith("audio/")) exe = "ffmpeg", args = {"-nostdin", "-v", "error", "-i", "file:" + path_, "-map", "0:a", "-f", "null", "-"};
#ifdef _WIN32
  // Windows'un kendi tar'ı bsdtar'dır; PATH'teki başka bir tar karışmasın.
  if (exe == "bsdtar") exe = qEnvironmentVariable("SystemRoot") + "/System32/tar.exe";
#endif
  if (exe.isEmpty()) {
    verdict_ = "unknown";
    return;
  }
  tool_ = std::make_unique<QProcess>();
  QProcess* p = tool_.get();
  p->setStandardOutputFile(QProcess::nullDevice());
  p->setStandardInputFile(QProcess::nullDevice());
#ifndef _WIN32
  p->setChildProcessModifier([] { ::setsid(); });  // şifre sormak için terminal bulamasın
#endif
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("LC_ALL", "C.UTF-8");
  p->setProcessEnvironment(env);
  const auto done = [this](const QString& verdict) {
    if (!tool_) return;
    tool_.release()->deleteLater();
    if (verdict_.isEmpty()) verdict_ = verdict;
    emit changed();
  };
  connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus status) {
    const QString text = QString::fromUtf8(p->readAllStandardError());
    if (text.contains("passphrase", Qt::CaseInsensitive) || text.contains("encrypted", Qt::CaseInsensitive)) return done("locked");
    if (status != QProcess::NormalExit || code != 0) return done("bad");
    // Sağlam videolarda da çıkabilen zaman damgası uyarıları sayılmaz.
    static const QRegularExpression harmless("monoton|timestamp|\\bdts\\b|\\bpts\\b", QRegularExpression::CaseInsensitiveOption);
    const auto lines = text.split('\n', Qt::SkipEmptyParts);
    done(std::ranges::any_of(lines, [](const QString& l) { return !harmless.match(l).hasMatch() && !l.contains("repeated"); }) ? "maybe" : "ok");
  });
  connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) {
    if (e == QProcess::FailedToStart) done("unknown");  // araç kurulu değil
  });
  p->start(exe, args, QIODevice::ReadOnly);
}

QString FileChecker::compare(const QString& text) const {
  // "SHA256: ab12…  dosya.iso" gibi yapıştırmalardan da özeti bulur.
  static const QRegularExpression hex("(?<![0-9a-fA-F])([0-9a-fA-F]{128}|[0-9a-fA-F]{64}|[0-9a-fA-F]{40}|[0-9a-fA-F]{32})(?![0-9a-fA-F])");
  if (text.trimmed().isEmpty()) return {};
  const auto m = hex.match(text);
  if (!m.hasMatch()) return "invalid";
  const QString value = m.captured(1).toLower();
  const QString ours = hashes_.value(static_cast<int>(value.size())).toString();
  return ours.isEmpty() ? QString() : ours == value ? "match" : "different";
}
