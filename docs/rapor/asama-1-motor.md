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

## Bağımsız inceleme

İki ciddi (disk hatasından sonra bozuk dosyanın "Bitti" görünmesi, zayıf ETag değişince eski ve yeni verinin karışması)
ve beş önemli bulgu düzeltildi. Her biri için önce başarısız olan bir test yazıldı.

### Ertelenen küçük bulgular

1. İndirme başladıktan sonraki ilk ~1 saniyede süreç ölürse sahipsiz bir `.kepce-part` kalabilir; dosya `ad (1)` olarak iner.
2. FAT/exFAT diskte (USB bellek) yer ayırma yavaş olabilir ve bu sırada bütün indirmeler bekleyebilir. Denenmedi.
3. Cloudflare'in 520–524 hataları yeniden denenmiyor.
4. Dosya asıl adını aldıktan hemen sonra elektrik kesilirse ad değişikliği diske inmemiş olabilir.
5. Link yenilemede yanlış adres girilirse eski adres kaybolur.
