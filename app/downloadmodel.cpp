#include "downloadmodel.h"

#include "videojobs.h"

#include <algorithm>
#include <functional>

#include "text.h"

using namespace kepce;

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString stateKey(State s) {
  switch (s) {
    case State::Downloading: return "active";
    case State::Scheduled: return "scheduled";
    case State::Paused: return "paused";
    case State::Finished: return "done";
    case State::Error: return "error";
    default: return "queued";
  }
}

QString detail(const DownloadInfo& i) {
  if (!i.note.empty() && i.state != State::Finished && i.state != State::Paused) return qs(i.note);
  const QString done = qs(sizeText(static_cast<double>(i.downloaded)));
  const QString amount = i.size >= 0 ? done + " / " + qs(sizeText(static_cast<double>(i.size))) : done + " indi";
  switch (i.state) {
    case State::Downloading: {
      if (i.activeConnections == 0 && i.downloaded == 0) return "Bağlanıyor…";
      QStringList parts{qs(sizeText(i.bytesPerSec)) + "/sn"};
      if (i.size > 0 && i.bytesPerSec > 1)
        parts << qs(timeText(static_cast<int64_t>(static_cast<double>(i.size - i.downloaded) / i.bytesPerSec))) + " kaldı";
      return (parts << amount).join(" · ");
    }
    case State::Paused: return i.downloaded > 0 ? "Duraklatıldı · " + amount : QString("Duraklatıldı");
    case State::Finished: return "Bitti · " + qs(sizeText(static_cast<double>(i.size)));
    case State::Error: return qs(errorText(i.error, i.httpStatus));
    default: return i.downloaded > 0 ? "Sırada · " + amount : QString("Sırada");
  }
}

QString fixFor(const DownloadInfo& i) {
  if (i.state != State::Error) return {};
  if (i.video) return "retry";
  if (i.error == ErrorCode::InvalidUrl) return "refresh";
  if (i.error == ErrorCode::HttpStatus && i.httpStatus >= 400 && i.httpStatus < 500 && i.httpStatus != 429) return "refresh";
  if (i.error == ErrorCode::RemoteChanged || i.error == ErrorCode::FileError) return "restart";
  return "retry";
}

QString iconFor(Category c) {
  switch (c) {
    case Category::Video: return "video-x-generic";
    case Category::Music: return "audio-x-generic";
    case Category::Archive: return "package-x-generic";
    case Category::Document: return "x-office-document";
    case Category::Program: return "application-x-executable";
    default: return "text-x-generic";
  }
}

}  // namespace

Category DownloadModel::categoryOf(const DownloadInfo& info) { return kepce::categoryOf(info.name, info.mimeType); }

int DownloadModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

bool DownloadModel::isWatchable(const DownloadInfo& i) {
  if (i.state != State::Downloading) return false;
  if (i.video) return i.watchable;
  const Category c = categoryOf(i);
  return !i.finalPath.empty() && (c == Category::Video || c == Category::Music);
}

QVariant DownloadModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() >= rowCount()) return {};
  const DownloadInfo& i = rows_[static_cast<size_t>(index.row())];
  switch (role) {
    case IdRole: return QVariant::fromValue<qint64>(i.id);
    case Qt::DisplayRole:
    case NameRole: return qs(i.name);
    case StateRole: return stateKey(i.state);
    case ProgressRole:
      if (i.state == State::Finished) return 1.0;
      return i.size > 0 ? static_cast<double>(i.downloaded) / static_cast<double>(i.size) : -1.0;
    case DetailRole:
      if (maybeOutdated(i)) {
        if (!updateLabel_.isEmpty()) return "Video indirilemedi. Video indirici eskimiş olabilir.";
        // İndirici zaten güncel; "yt-dlp'yi güncelle" demenin yararı yok. Daha belirli açıklama varsa o kalır.
        if (i.note.starts_with("Video indirilemedi")) return "Video indirilemedi. Site değişmiş olabilir; birkaç gün sonra yeniden dene.";
      }
      return i.state == State::Scheduled && scheduleText_ ? scheduleText_(i.id) : detail(i);
    case FixRole: return maybeOutdated(i) && !updateLabel_.isEmpty() ? QString("update") : fixFor(i);
    case IconRole: return iconFor(categoryOf(i));
    case CategoryRole: return static_cast<int>(categoryOf(i));
    case UrlRole: return qs(i.url);
    case ResumableRole: return i.resumable;
    case VideoRole: return i.video;
    case WatchableRole: return isWatchable(i);
    default: return {};
  }
}

QHash<int, QByteArray> DownloadModel::roleNames() const {
  return {{IdRole, "downloadId"}, {NameRole, "name"},   {StateRole, "status"},      {ProgressRole, "progress"},
          {DetailRole, "detail"}, {FixRole, "fix"},     {IconRole, "iconName"},     {CategoryRole, "category"},
          {UrlRole, "url"},       {ResumableRole, "resumable"}, {VideoRole, "isVideo"},
          {WatchableRole, "watchable"}};
}

int DownloadModel::rowOf(qint64 id) const {
  const auto it = std::ranges::lower_bound(rows_, id, std::greater{}, &DownloadInfo::id);
  return it != rows_.end() && it->id == id ? static_cast<int>(it - rows_.begin()) : -1;
}

const DownloadInfo* DownloadModel::find(qint64 id) const {
  const int row = rowOf(id);
  return row < 0 ? nullptr : &rows_[static_cast<size_t>(row)];
}

State DownloadModel::apply(const DownloadInfo& info) {
  if (const int row = rowOf(info.id); row >= 0) {
    DownloadInfo& current = rows_[static_cast<size_t>(row)];
    const State before = current.state;
    current = info;
    emit dataChanged(index(row), index(row));
    return before;
  }
  const auto at = std::ranges::lower_bound(rows_, info.id, std::greater{}, &DownloadInfo::id);
  const int row = static_cast<int>(at - rows_.begin());
  beginInsertRows({}, row, row);
  rows_.insert(at, info);
  endInsertRows();
  return State::Queued;
}

bool DownloadModel::maybeOutdated(const DownloadInfo& i) const {
  return updatable_ && i.video && i.state == State::Error && VideoJobs::mayBeOutdated(qs(i.note));
}

void DownloadModel::setUpdate(bool supported, const QString& label) {
  updatable_ = supported;
  updateLabel_ = label;
  if (rowCount() > 0) emit dataChanged(index(0), index(rowCount() - 1), {DetailRole, FixRole});
}

void DownloadModel::refreshScheduled() {
  for (int row = 0; row < rowCount(); ++row)
    if (rows_[static_cast<size_t>(row)].state == State::Scheduled) emit dataChanged(index(row), index(row), {DetailRole});
}

void DownloadModel::remove(qint64 id) {
  const int row = rowOf(id);
  if (row < 0) return;
  beginRemoveRows({}, row, row);
  rows_.erase(rows_.begin() + row);
  endRemoveRows();
}

bool FilterModel::inGroup(State s, const QString& group) {
  if (group == "active") return s == State::Downloading;
  if (group == "done") return s == State::Finished;
  if (group == "waiting") return s != State::Downloading && s != State::Finished;
  return true;
}

bool FilterModel::filterAcceptsRow(int row, const QModelIndex&) const {
  const DownloadInfo& i = static_cast<DownloadModel*>(sourceModel())->all()[static_cast<size_t>(row)];
  return inGroup(i.state, group_) && (category_ < 0 || category_ == static_cast<int>(DownloadModel::categoryOf(i))) &&
         (search_.isEmpty() || qs(i.name).contains(search_, Qt::CaseInsensitive));
}

void FilterModel::refresh() {
  invalidate();
  emit changed();
}

void FilterModel::setGroup(const QString& group) { if (group_ != group) group_ = group, refresh(); }
void FilterModel::setCategory(int category) { if (category_ != category) category_ = category, refresh(); }
void FilterModel::setSearch(const QString& text) { if (search_ != text) search_ = text, refresh(); }
