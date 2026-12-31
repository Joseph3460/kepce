#pragma once
#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <functional>

#include "category.h"
#include "engine.h"

// Bütün indirmeler; en yeni en üstte.
class DownloadModel : public QAbstractListModel {
  Q_OBJECT
 public:
  enum Role {
    IdRole = Qt::UserRole + 1,
    NameRole,
    StateRole,     // "active", "queued", "scheduled", "paused", "done", "error"
    ProgressRole,  // 0–1; bilinmiyorsa -1
    DetailRole,    // "30 MB/sn · 1 dk 12 sn kaldı · 120 MB / 400 MB"
    FixRole,       // hatada önerilen çözüm: "retry", "refresh", "restart", "update"
    IconRole,
    CategoryRole,
    UrlRole,
    ResumableRole,
    VideoRole,
    WatchableRole  // inerken izlenebilir
  };
  using QAbstractListModel::QAbstractListModel;

  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Ekler veya günceller; önceki durumu döner (yeniyse Queued).
  kepce::State apply(const kepce::DownloadInfo& info);
  void remove(qint64 id);
  const kepce::DownloadInfo* find(qint64 id) const;
  const std::vector<kepce::DownloadInfo>& all() const { return rows_; }
  // "scheduled" satırların metni; saatler arka uçta tutulur.
  void setScheduleText(std::function<QString(qint64)> text) { scheduleText_ = std::move(text); }
  // Güncellenebilen yt-dlp varsa: label boş değilse eskimiş olabilecek hatalarda güncelleme önerilir.
  void setUpdate(bool supported, const QString& label);
  void refreshScheduled();
  static bool isWatchable(const kepce::DownloadInfo& info);
  static kepce::Category categoryOf(const kepce::DownloadInfo& info);

 private:
  bool maybeOutdated(const kepce::DownloadInfo& info) const;
  int rowOf(qint64 id) const;
  std::function<QString(qint64)> scheduleText_;
  bool updatable_ = false;
  QString updateLabel_;
  std::vector<kepce::DownloadInfo> rows_;  // id'ye göre azalan
};

// Kenar çubuğu ve arama kutusuna göre süzülmüş liste.
class FilterModel : public QSortFilterProxyModel {
  Q_OBJECT
  Q_PROPERTY(QString group MEMBER group_ WRITE setGroup NOTIFY changed)
  Q_PROPERTY(int category MEMBER category_ WRITE setCategory NOTIFY changed)
  Q_PROPERTY(QString search MEMBER search_ WRITE setSearch NOTIFY changed)
 public:
  using QSortFilterProxyModel::QSortFilterProxyModel;
  void setGroup(const QString& group);  // "all", "active", "waiting", "done"
  void setCategory(int category);       // -1: hepsi
  void setSearch(const QString& text);
  static bool inGroup(kepce::State state, const QString& group);

 signals:
  void changed();

 protected:
  bool filterAcceptsRow(int row, const QModelIndex& parent) const override;

 private:
  void refresh();
  QString group_ = "all", search_;
  int category_ = -1;
};
