// Windows bir .py dosyasını doğrudan program gibi çalıştıramaz; testler bu küçük aracıyı kullanır.
#include <QCoreApplication>
#include <QProcess>

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  QProcess p;
  p.setProcessChannelMode(QProcess::ForwardedChannels);
  p.setInputChannelMode(QProcess::ForwardedInputChannel);
  p.start("python3", QStringList{SCRIPT} + app.arguments().mid(1));
  if (!p.waitForFinished(-1)) return 127;
  return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : 1;
}
