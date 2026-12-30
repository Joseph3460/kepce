#pragma once
#include <QString>
#include <QStringList>

// Tarayıcılara kepce-host'un yerini bildirir (native messaging kayıt dosyaları).
// Yalnızca home altında klasörü bulunan tarayıcılara yazar; yazdığı dosyaları döner.
QStringList registerWithBrowsers(const QString& home, const QString& hostPath);
