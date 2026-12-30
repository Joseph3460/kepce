# 1. Aşama raporu: indirme motoru

Ölçümler yerel test sunucusuyla, 2026-12-31'de yapıldı. İnternetteki hızlar farklı olur.

| Ölçüm | Sonuç |
|---|---|
| 8 MiB, bağlantı başına 4 MiB/sn: 1 bağlantı | 1,99 sn |
| Aynı dosya: 8 bağlantı | 0,26 sn |
| 1 GiB indirirken en yüksek bellek (Release, `VmHWM`) | 14,3 MB |
| 1 GiB için toplam işlemci süresi | 0,95 sn |
| 1 MiB/sn sınırıyla 4 MiB (iki dosya) | 3,78 sn |

Bellek ölçümü yalnızca komut satırı aracınındır; pencereli arayüz daha çok bellek kullanacak.
