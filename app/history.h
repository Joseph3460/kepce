#pragma once
#include <QDateTime>
#include <QString>
#include <QVariantMap>
#include <vector>

// Biten indirmelerin kalıcı kaydı; listeden silinenler de burada kalır. Adresler okunur halde
// tutulmaz: aynı dosyayı tanımak için özeti, aylık döküm için yalnızca site adı saklanır.
class History {
 public:
  struct Entry {
    QDateTime time;
    QString key, name, path, site;  // key: adresin özeti
    qint64 size = 0;
    int category = 0;
  };

  explicit History(const QString& path);
  bool isNew() const { return isNew_; }  // dosya hiç yoktu
  void add(const Entry& entry);
  void clear();
  void moved(const QString& from, const QString& to);  // dosyanın adı değişti
  const Entry* find(const QString& key) const;                    // en yenisi; yoksa nullptr
  const Entry* findFile(const QString& name, qint64 size) const;  // adresi değişmiş aynı dosya
  // {title, count, sizeText, categories: [{name, count, sizeText, share}], sites: aynısı}
  QVariantMap month(QDate anyDay) const;
  bool hasBefore(QDate firstDay) const;

  static QString keyOf(const QString& url, const QString& variant = {});
  static QString siteOf(const QString& url);  // "https://dl2.ornek.com.tr/x" -> "ornek.com.tr"

 private:
  QString path_;
  bool isNew_ = false;
  std::vector<Entry> entries_;  // eskiden yeniye
};
