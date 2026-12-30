// Kepçe: pencere, sistem tepsisi ve tek kopya denetimi.
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QMessageBox>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <unistd.h>

#include "backend.h"

namespace {

QString socketName() { return "kepce-" + QString::number(::getuid()); }

// Çalışan bir Kepçe varsa linkleri ona iletir ve true döner.
bool handOver(const QStringList& urls) {
  QLocalSocket socket;
  socket.connectToServer(socketName());
  if (!socket.waitForConnected(500)) return false;
  // İlk satır: Wayland'da pencereyi öne getirme izni. Ötekiler: linkler.
  socket.write((QStringList{qEnvironmentVariable("XDG_ACTIVATION_TOKEN")} + urls).join('\n').toUtf8());
  socket.waitForBytesWritten(1000);
  socket.disconnectFromServer();
  if (socket.state() != QLocalSocket::UnconnectedState) socket.waitForDisconnected(1000);
  return true;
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
  QApplication app(argc, argv);
  app.setApplicationName("kepce");
  app.setApplicationDisplayName("Kepçe");
  app.setApplicationVersion(KEPCE_VERSION);
  app.setDesktopFileName("io.github.joseph3460.Kepce");
  const QIcon icon = QIcon::fromTheme("io.github.joseph3460.Kepce", QIcon(":/kepce.svg"));
  app.setWindowIcon(icon);
  app.setQuitOnLastWindowClosed(false);

  const QStringList urls = app.arguments().mid(1);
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

  // Veritabanı kilidini aldığımıza göre kalan soket eski bir çökmedendir.
  QLocalServer::removeServer(socketName());
  QLocalServer server;
  server.setSocketOptions(QLocalServer::UserAccessOption);
  server.listen(socketName());

  if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) QQuickStyle::setStyle("org.kde.desktop");
  qmlRegisterSingletonInstance("Kepce.Backend", 1, 0, "Backend", backend.get());
  auto qml = std::make_unique<QQmlApplicationEngine>();
  qml->loadFromModule("Kepce", "Main");
  if (qml->rootObjects().isEmpty()) return 1;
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
  QObject::connect(backend.get(), &Backend::downloadFinished, &tray, [&](qint64 id, const QString& name) {
    notified = id;
    tray.showMessage("İndirme bitti", name, icon);
  });
  QObject::connect(backend.get(), &Backend::downloadFailed, &tray, [&](qint64, const QString& name, const QString& reason) {
    notified = 0;
    tray.showMessage("İndirme durdu", name + "\n" + reason, QSystemTrayIcon::Warning);
  });
  QObject::connect(&tray, &QSystemTrayIcon::messageClicked, &app, [&] {
    if (notified) backend->openFolder(notified);
    else showWindow(window);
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

  QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
    while (QLocalSocket* socket = server.nextPendingConnection()) {
      QObject::connect(socket, &QLocalSocket::disconnected, &app, [window, socket] {
        QStringList lines = QString::fromUtf8(socket->read(64 * 1024)).split('\n');
        socket->deleteLater();
        const QString token = lines.takeFirst();
        if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        showWindow(window);
        openLinks(window, lines);
      });
    }
  });

  openLinks(window, urls);
  const int result = app.exec();
  qml.reset();  // arayüz, arka uçtan önce yıkılmalı
  return result;
}
