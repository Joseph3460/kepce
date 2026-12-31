#pragma once
#include <QProcess>

// Yardımcı programları (yt-dlp ve başlattığı ffmpeg) tek grup olarak yönetir: biri durunca hepsi
// durur, Kepçe çökerse arkada kalmazlar.
namespace childprocess {
void prepare(QProcess& process);  // start()'tan önce
void started(QProcess& process);  // başladıktan sonra
void stop(QProcess& process);     // hepsini durdurur ve bekler
}  // namespace childprocess
