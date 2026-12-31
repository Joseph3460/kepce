# 8. Aşama raporu: Windows deneme sürümü

- Sisteme özgü dosya, süreç, tarayıcı kaydı, oyun/mikrofon algılama ve kapatma bölümlerinin Windows karşılıkları yazıldı.
- GitHub Actions gerçek Windows'ta derler, sınar, paketler ve kurulum programını dener (`.github/workflows/windows.yml`, `windows` dalı).
- Kurulum programı yönetici izni istemez; Qt, KDE parçaları, yt-dlp (yayımlanan özetle doğrulanır) ve ffmpeg içindedir.

Ek düzeltmeler: ondalık ayırıcı her sistemde virgül; hazır düğmeler her zaman Türkçe; pencere yüklenemezse nedeni gösterilir.

Denetim: Windows'ta 160 test; açık ve koyu görünümde bütün pencereler ve gerçek tıklamalar; kurma, açıkken üstüne kurmayı reddetme, kaldırma.
Disk eşitleme hatası testleri yalnızca Linux'ta çalışır.

Denenmeyenler: Chrome ve Edge, gerçek oyun, telefona gönderme, kapatma, gerçek bir kullanıcının Windows'u.
