#include "history.h"

#include <QCryptographicHash>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>
#include <map>

#include "category.h"
#include "text.h"

namespace {
QString sizeOf(qint64 bytes) { return QString::fromStdString(kepce::sizeText(static_cast<double>(bytes))); }

QByteArray lineOf(const History::Entry& e) {
  return "\n" + QJsonDocument(QJsonObject{{"zaman", e.time.toString(Qt::ISODate)}, {"ozet", e.key}, {"ad", e.name}, {"yol", e.path},
                                          {"site", e.site}, {"boyut", e.size}, {"tur", e.category}})
                    .toJson(QJsonDocument::Compact);
}
}  // namespace

History::History(const QString& path) : path_(path) {
  QFile f(path_);
  isNew_ = !f.exists();
  if (!f.open(QIODevice::ReadOnly)) return;
  while (!f.atEnd()) {  // her satır bir kayıt; yarım kalan son satır atlanır
    const QJsonObject o = QJsonDocument::fromJson(f.readLine()).object();
    const QDateTime time = QDateTime::fromString(o["zaman"].toString(), Qt::ISODate);
    if (!time.isValid()) continue;
    entries_.push_back({time, o["ozet"].toString(), o["ad"].toString(), o["yol"].toString(), o["site"].toString(), o["boyut"].toInteger(),
                        std::clamp(o["tur"].toInt(), 0, kepce::kCategoryCount - 1)});
  }
}

void History::add(const Entry& e) {
  entries_.push_back(e);
  QFile f(path_);
  if (!f.open(QIODevice::Append, QFile::ReadOwner | QFile::WriteOwner)) return;
  f.write(lineOf(e));
}

void History::moved(const QString& from, const QString& to) {
  // Kayıtlar "/" ile tutulur; Windows'tan gelen yolda "\\" olabilir.
  const QString before = QFileInfo(from).filePath(), after = QFileInfo(to).filePath();
  bool changed = false;
  for (Entry& e : entries_) {
    if (e.path != before) continue;
    e.path = after;
    e.name = QFileInfo(to).fileName();
    changed = true;
  }
  if (!changed) return;
  QSaveFile f(path_);
  if (!f.open(QIODevice::WriteOnly)) return;
  f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
  for (const Entry& e : entries_) f.write(lineOf(e));
  f.commit();
}

void History::clear() {
  entries_.clear();
  QFile f(path_);
  (void)f.open(QIODevice::WriteOnly | QIODevice::Truncate, QFile::ReadOwner | QFile::WriteOwner);
}

const History::Entry* History::find(const QString& key) const {
  const auto it = std::find_if(entries_.rbegin(), entries_.rend(), [&](const Entry& e) { return e.key == key; });
  return it == entries_.rend() ? nullptr : &*it;
}

const History::Entry* History::findFile(const QString& name, qint64 size) const {
  if (size <= 0) return nullptr;
  const auto it = std::find_if(entries_.rbegin(), entries_.rend(), [&](const Entry& e) { return e.size == size && e.name == name; });
  return it == entries_.rend() ? nullptr : &*it;
}

QString History::keyOf(const QString& url, const QString& variant) {
  const QByteArray text = QUrl(url).adjusted(QUrl::RemoveFragment).toEncoded() + "\n" + variant.toUtf8();
  return QString::fromLatin1(QCryptographicHash::hash(text, QCryptographicHash::Sha256).toHex().left(32));
}

QString History::siteOf(const QString& url) {
  const QString host = QUrl(url).host().toLower();
  if (host.isEmpty() || !QHostAddress(host).isNull()) return host;
  const QStringList parts = host.split('.');
  static const QStringList second{"com", "co", "org", "net", "gov", "edu", "ac", "bel", "gen", "k12"};
  const qsizetype keep = parts.size() >= 3 && parts.last().size() == 2 && second.contains(parts[parts.size() - 2]) ? 3 : 2;
  return parts.mid(std::max<qsizetype>(0, parts.size() - keep)).join('.');
}

bool History::hasBefore(QDate firstDay) const {
  return std::ranges::any_of(entries_, [&](const Entry& e) { return e.time.date() < firstDay; });
}

QVariantMap History::month(QDate day) const {
  struct Sum { int count = 0; qint64 size = 0; };
  Sum all;
  std::map<QString, Sum> categories, sites;
  for (const Entry& e : entries_) {
    if (e.time.date().year() != day.year() || e.time.date().month() != day.month()) continue;
    for (Sum* s : {&all, &categories[QString::fromStdString(kepce::categoryName(static_cast<kepce::Category>(e.category)))], &sites[e.site]})
      ++s->count, s->size += e.size;
  }
  const auto rows = [&](const std::map<QString, Sum>& sums, size_t limit) {
    std::vector<std::pair<QString, Sum>> sorted(sums.begin(), sums.end());
    std::ranges::stable_sort(sorted, [](const auto& a, const auto& b) { return a.second.size > b.second.size; });
    QVariantList out;
    for (size_t i = 0; i < std::min(limit, sorted.size()); ++i)
      out << QVariantMap{{"name", sorted[i].first}, {"count", sorted[i].second.count}, {"sizeText", sizeOf(sorted[i].second.size)},
                         {"share", all.size > 0 ? static_cast<double>(sorted[i].second.size) / static_cast<double>(all.size) : 0.0}};
    return out;
  };
  return {{"title", QLocale(QLocale::Turkish).toString(day, "MMMM yyyy")}, {"count", all.count}, {"sizeText", sizeOf(all.size)},
          {"categories", rows(categories, 6)}, {"sites", rows(sites, 5)}};
}
