#pragma once
#include <QString>
#include <QStringList>

// Tarayıcılara kepce-host'un yerini bildirir (native messaging kayıt dosyaları).
// Windows'ta home yerine kayıt dosyalarının yazılacağı klasör verilir.
// Yalnızca home altında klasörü bulunan tarayıcılara yazar; yazdığı dosyaları döner.
QStringList registerWithBrowsers(const QString& home, const QString& hostPath);
