# 4. Aşama raporu: video düğmesi

- Zen, Firefox ve Chrome'da uçtan uca 13'er deneme geçti (yerel sayfada düz MP4 ve HLS akışı dahil).
- Kurulu sürümle gerçek bir YouTube videosu MP4 ve MP3 olarak indirildi (düğmeyle değil, köprü üzerinden).
- Zen, eklenti iletilerinde `sender.tab` bilgisini vermiyor; eklenti buna güvenmez.

Bilinen sınırlar: giriş isteyen, kopya korumalı ve canlı yayınlar; akış sayfalarında (X, Instagram ana sayfası) videonun
kendi sayfası açılmalı; düğme tam ekranda görünmez; hız sınırı değişince süren video yeniden bağlanır.
