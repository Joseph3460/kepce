#pragma once
// tests/server.py sunucusunu başlatan ve sorgulayan yardımcılar.
#include <curl/curl.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

struct HttpReply {
  long status = 0;
  CURLcode result = CURLE_OK;
  std::map<std::string, std::string> headers;  // adlar küçük harf
  QByteArray body;
};

inline HttpReply httpGet(const std::string& url, const std::vector<std::string>& headers = {}, bool post = false) {
  HttpReply r;
  CURL* c = curl_easy_init();
  curl_slist* list = nullptr;
  for (const auto& h : headers) list = curl_slist_append(list, h.c_str());
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_HTTPHEADER, list);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_PROXY, "");
  if (post) curl_easy_setopt(c, CURLOPT_POSTFIELDS, "");
  curl_write_callback onBody = [](char* p, size_t s, size_t n, void* u) {
    static_cast<QByteArray*>(u)->append(p, static_cast<qsizetype>(s * n));
    return s * n;
  };
  curl_write_callback onHeader = [](char* p, size_t s, size_t n, void* u) {
    const QByteArray line(p, static_cast<qsizetype>(s * n));
    const auto colon = line.indexOf(':');
    if (colon > 0)
      (*static_cast<std::map<std::string, std::string>*>(u))[line.left(colon).toLower().toStdString()] =
          line.mid(colon + 1).trimmed().toStdString();
    return s * n;
  };
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onBody);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &r.body);
  curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, onHeader);
  curl_easy_setopt(c, CURLOPT_HEADERDATA, &r.headers);
  r.result = curl_easy_perform(c);
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
  curl_slist_free_all(list);
  curl_easy_cleanup(c);
  return r;
}

class TestServer {
 public:
  TestServer() {
    process_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process_.start("python3", {QStringLiteral(TEST_DIR "/server.py")});
    if (!process_.waitForReadyRead(10000)) throw std::runtime_error("test sunucusu açılmadı");
    base_ = "http://127.0.0.1:" + process_.readLine().trimmed().toStdString();
  }
  ~TestServer() {
    process_.closeWriteChannel();  // sunucu stdin kapanınca çıkar
    if (!process_.waitForFinished(3000)) process_.kill(), process_.waitForFinished();
  }
  std::string url(const std::string& query = "") const { return base_ + "/file.bin?" + query; }
  void set(const std::string& query) const { httpGet(base_ + "/set?" + query, {}, true); }
  const QJsonArray log() const { return QJsonDocument::fromJson(httpGet(base_ + "/log").body).array(); }

  static QByteArray body(int64_t size, int seed = 0) {
    QByteArray b(size, Qt::Uninitialized);
    for (int64_t i = 0; i < size; ++i) b.data()[i] = static_cast<char>(i * 31 + (i >> 8) * 17 + (i >> 16) * 13 + seed);
    return b;
  }

 private:
  QProcess process_;
  std::string base_;
};
