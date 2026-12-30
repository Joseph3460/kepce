# 4. Aşama raporu: her videoda indirme simgesi

Görünen her videonun sağ üstünde küçük bir simge durur; tıklayınca indirme seçenekleri açılır.

Bir video için sırayla: doğrudan dosyaysa Kepçe'nin motoru; değilse oynatıcının istediği yayın listesi (HLS/DASH);
o da olmazsa sayfa adresi `yt-dlp` ile denenir. Yayın listesi, videonun süresiyle karşılaştırılarak seçilir; böylece
araya giren reklam inmez. Kopya korumalı (DRM) yayınlar indirilmez.

Zen, Firefox ve Chrome'da 19'ar uçtan uca deneme geçti: düz video, HLS, kaynağını saklayan (blob) oynatıcı + reklam tuzağı,
başka siteden gömülü oynatıcı. Denemeler yerel sayfalarla yapıldı.

Notlar:
- Zen, eklenti iletilerinde `sender.tab` vermez; yayınlar isteyen siteye göre eşleştirilir.
- Sitenin çerezleri `yt-dlp`ye 0600 izinli geçici dosyayla verilir, iş bitince silinir. YouTube çerezleri hiç verilmez.
- Sınırlar: canlı yayınlar denenmedi; yayını şifreli veya kendine özgü biçimde gönderen siteler inmeyebilir.
