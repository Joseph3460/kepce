# Aşama 9: Doğru görüntü ve ses

Sorun: bazı sitelerde yalnızca ses iniyor, bazılarında altyazılı seçiliyken dublaj geliyordu.

| Neden | Çözüm |
|---|---|
| Sesin yayın listesi video sanılıyordu | Ana liste yeğlenir; yoksa inen dosyaya bakılır, eksik görüntü veya ses öteki listelerden tamamlanır |
| Dublaj görüntünün içindeyken yt-dlp seçilen sesi atıyordu | Seçilen ses ayrıca indirilip onun yerine konur |
| 250 istekten sonra açılan yayın görülmüyordu | Yayın listeleri ayrıca izlenir, en yenisi önce gelir |
| Seçili ses anlaşılmayınca varsayılan iniyordu | "Hangi sesle insin?" diye sorulur (HLS ve DASH) |

![Ses sorusu](asamalar/18-dogru-ses/ses-sor.png)

Denetim: 187 test; gerçek Zen, Firefox ve Chrome'da gerçek yt-dlp ile yerel deneme yayınları.
