#pragma once
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

// Bilgisayarda oyun veya görüşme sürüyor mu? Oyun, süreç listesinden; görüşme, mikrofonu
// kullanan bir uygulama olmasından anlaşılır. Ses dinlenmez, yalnızca kullanım bilgisi okunur.
class ActivityWatcher : public QObject {
  Q_OBJECT
 public:
  enum Activity { None, Game, Call };
  Q_ENUM(Activity)

  explicit ActivityWatcher(QObject* parent = nullptr);
  ~ActivityWatcher() override;
  void setActive(bool active);  // indirme yokken yoklanmaz

  static bool isGame(const QStringList& commandLine);
#ifdef _WIN32
  static bool microphoneInUse();
#endif
  static bool usesMicrophone(const QByteArray& sourceOutputsJson);  // pactl -f json list source-outputs

 signals:
  void checked(ActivityWatcher::Activity activity);  // her yoklamada

 private:
  void check();
  static bool gameRunning();

  QTimer timer_;
  QProcess pactl_;
};
