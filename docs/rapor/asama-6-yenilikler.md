# 6. Aşama raporu: IDM'de olmayan üç özellik

- **Videodan bölüm:** eklentide "Bir bölümünü indir…" paneli, pencerede "Yalnızca bir bölümünü indir". Kesim yeniden kodlanarak
  tam istenen karede başlar. Videonun dışındaki aralıkta yt-dlp boş dosya bırakıp "başarılı" der; Kepçe bunu hataya çevirir.
- **Akıllı hız:** Steam, gamescope, Lutris, umu ve Minecraft oyunları süreç listesinden; görüşme, mikrofon kullanımından anlaşılır.
  Ekran kaydı ve Steam'deki Godot sayılmaz. Yoklama ~7 ms, 3 saniyede bir, yalnızca indirme sürerken. Bitince ~9 sn sonra hızlanır.
- **Telefona gönder:** tek dosyalık, rastgele adresli küçük sunucu + QR; eşleşmiş KDE Connect telefonuna doğrudan gönderme.

Denetim: 125 test, ASan/UBSan ve TSan temiz. QR ekran görüntüsünden okutuldu, dosya ağ adresinden birebir indi.

Denenmeyenler: gerçek oyun, gerçek görüşme, gerçek telefon.

Sınırlar: bölüm indirmede ilerleme yüzdesi yoktur, duraklatılırsa baştan başlar ve hız sınırı uygulanmaz.
Atlamayı desteklemeyen sunucudan bölüm alınamaz. Bazı ortak ağlar cihazların birbirine ulaşmasını engeller.
