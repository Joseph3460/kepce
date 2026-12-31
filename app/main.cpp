// Kepçe: pencere, sistem tepsisi ve tek kopya denetimi.
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QJsonArray>
#include <QLibraryInfo>
#include <QMenu>
#include <QMessageBox>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTranslator>

#include "backend.h"
#include "browsers.h"
#include "ipc.h"
#include "theme.h"

namespace {

// Çalışan bir Kepçe varsa linkleri ona iletir ve true döner.
bool handOver(const QStringList& urls) {
  // Belirteç, Wayland'da pencereyi öne getirme iznidir.
  return !Ipc::send(Ipc::defaultName(),
                    {{"type", "show"},
                     {"token", qEnvironmentVariable("XDG_ACTIVATION_TOKEN")},
                     {"urls", QJsonArray::fromStringList(urls)}},
                    2000)
              .isEmpty();
}

void showWindow(QQuickWindow* window) {
  window->show();
  window->raise();
  window->requestActivate();
}

void openLinks(QQuickWindow* window, const QStringList& urls) {
  if (!urls.isEmpty()) QMetaObject::invokeMethod(window, "openAddDialog", Q_ARG(QVariant, urls.first()));
}

}  // namespace

int main(int argc, char** argv) {
  setupIcons();
  QApplication app(argc, argv);
  // Arayüz Türkçe; "Kapat" gibi hazır düğmeler de sistemin dilinden bağımsız Türkçe olsun.
  QTranslator turkish;
  if (turkish.load("qtbase_tr", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) app.installTranslator(&turkish);
  app.setApplicationName("kepce");
  app.setApplicationDisplayName("Kepçe");
  app.setApplicationVersion(KEPCE_VERSION);
  app.setDesktopFileName("io.github.joseph3460.Kepce");
#ifdef _WIN32
  // Yanında gelen yardımcı programlar (yt-dlp, ffmpeg) bulunabilsin.
  qputenv("PATH", (QDir::toNativeSeparators(app.applicationDirPath()) + ";" + qEnvironmentVariable("PATH")).toLocal8Bit());
#endif
  const QIcon icon = QIcon::fromTheme("io.github.joseph3460.Kepce", QIcon(":/kepce.svg"));
  app.setWindowIcon(icon);
  app.setQuitOnLastWindowClosed(false);

  QStringList urls = app.arguments().mid(1);
  const bool background = urls.removeAll("--background") > 0;  // tarayıcı köprüsü böyle açar
  if (handOver(urls)) return 0;

  const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/kepce";
  const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kepce/kepce.conf";
  std::unique_ptr<Backend> backend;
  try {
    backend = std::make_unique<Backend>(state + "/kepce.db", config);
  } catch (const std::exception& e) {
    QMessageBox::critical(nullptr, "Kepçe açılamadı", QString::fromUtf8(e.what()));
    return 1;
  }

  // Veritabanı kilidini aldığımıza göre kalan soket eski bir çökmedendir; Ipc onu temizler.
  Ipc ipc(*backend);
  ipc.listen(Ipc::defaultName());
#ifdef _WIN32
  registerWithBrowsers(state + "/tarayici", app.applicationDirPath() + "/kepce-host.exe");
#else
  registerWithBrowsers(QDir::homePath(), app.applicationDirPath() + "/kepce-host");
#endif

  if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) QQuickStyle::setStyle("org.kde.desktop");
  qmlRegisterSingletonInstance("Kepce.Backend", 1, 0, "Backend", backend.get());
  auto qml = std::make_unique<QQmlApplicationEngine>();
  if (background && QSystemTrayIcon::isSystemTrayAvailable()) qml->setInitialProperties({{"visible", false}});
  QStringList problems;
  const auto collect = QObject::connect(qml.get(), &QQmlEngine::warnings, &app, [&](const QList<QQmlError>& errors) {
    for (const QQmlError& e : errors) problems << e.toString();
  });
  qml->loadFromModule("Kepce", "Main");
  if (qml->rootObjects().isEmpty()) {
    QMessageBox::critical(nullptr, "Kepçe açılamadı", "Pencere yüklenemedi. Kurulum eksik olabilir.\n\n" + problems.join('\n'));
    return 1;
  }
  QObject::disconnect(collect);
  auto* window = qobject_cast<QQuickWindow*>(qml->rootObjects().first());

  QSystemTrayIcon tray(icon);
  QMenu menu;
  menu.addAction(QIcon::fromTheme("window"), "Kepçe'yi göster", &app, [window] { showWindow(window); });
  menu.addAction(QIcon::fromTheme("list-add"), "Link ekle", &app, [window] {
    showWindow(window);
    QMetaObject::invokeMethod(window, "openAddDialog", Q_ARG(QVariant, QString()));
  });
  menu.addSeparator();
  menu.addAction(QIcon::fromTheme("media-playback-pause"), "Tümünü duraklat", backend.get(), &Backend::pauseAll);
  menu.addAction(QIcon::fromTheme("media-playback-start"), "Tümünü sürdür", backend.get(), &Backend::resumeAll);
  menu.addSeparator();
  menu.addAction(QIcon::fromTheme("application-exit"), "Çık", &app, &QCoreApplication::quit);
  tray.setContextMenu(&menu);
  tray.setToolTip("Kepçe");
  tray.show();

  QObject::connect(&tray, &QSystemTrayIcon::activated, &app, [window](QSystemTrayIcon::ActivationReason reason) {
    if (reason != QSystemTrayIcon::Trigger) return;
    if (window->isVisible() && window->isActive()) window->hide();
    else showWindow(window);
  });
  QObject::connect(backend.get(), &Backend::summaryChanged, &tray, [&] {
    const QString speed = backend->speedText();
    tray.setToolTip(speed.isEmpty() ? "Kepçe" : "Kepçe · " + speed);
  });

  qint64 notified = 0;  // son bildirimin ait olduğu indirme
  QObject::connect(backend.get(), &Backend::shutdownChanged, &tray, [&] {
    if (backend->shutdownIn() == Backend::kShutdownDelay) showWindow(window);  // vazgeçme düğmesi görünsün
  });
  QObject::connect(backend.get(), &Backend::downloadFinished, &tray, [&](qint64 id, const QString& name) {
    notified = id;
    tray.showMessage("İndirme bitti", name, icon);
  });
  QObject::connect(backend.get(), &Backend::downloadFailed, &tray, [&](qint64, const QString& name, const QString& reason) {
    notified = 0;
    tray.showMessage("İndirme durdu", name + "\n" + reason, QSystemTrayIcon::Warning);
  });
  QObject::connect(&tray, &QSystemTrayIcon::messageClicked, &app, [&] {
    const QString problem = notified ? backend->openFolder(notified) : QString();
    if (notified && problem.isEmpty()) return;
    showWindow(window);
    if (!problem.isEmpty()) QMetaObject::invokeMethod(window, "tell", Q_ARG(QVariant, problem));
  });

  // Pencere kapanınca indirmeler sürsün; tepsi yoksa uygulama gerçekten kapanır.
  QObject::connect(window, &QWindow::visibleChanged, &app, [&](bool visible) {
    if (visible) return;
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return app.quit();
    QSettings settings(config, QSettings::IniFormat);
    if (settings.value("tepsiAnlatildi").toBool()) return;
    settings.setValue("tepsiAnlatildi", true);
    notified = 0;
    tray.showMessage("Kepçe çalışmayı sürdürüyor",
                     "İndirmeler arka planda devam eder. Tamamen kapatmak için saatin yanındaki simgeye sağ tıkla, Çık'ı seç.", icon);
  });

  QObject::connect(&ipc, &Ipc::showRequested, &app, [window](const QString& token, const QStringList& links) {
    if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    showWindow(window);
    openLinks(window, links);
  });
  QObject::connect(backend.get(), &Backend::browserDownloadStarted, &tray, [&](const QString& name, const QString& note) {
    notified = 0;
    tray.showMessage("İndiriliyor", note.isEmpty() ? name : name + "\n" + note, icon);
  });

  openLinks(window, urls);
  const int result = app.exec();
  qml.reset();  // arayüz, arka uçtan önce yıkılmalı
  return result;
}
