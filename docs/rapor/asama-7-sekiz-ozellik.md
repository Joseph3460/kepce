# 7. Aşama raporu: sekiz yeni özellik

- **Altyazı:** Kalite listesinde ve eklenti menüsünde "Yalnızca altyazı". Türkçe ve İngilizce, SRT biçiminde; otomatik altyazı da olur.
- **Oynatma listesi:** videolar işaretlenerek seçilir, listenin adını taşıyan klasöre sıra numarasıyla iner. En çok 300 video gösterilir.
- **İnerken aç:** göz simgesi dosyayı Haruna, mpv veya VLC'de açar. Oynatıcı nereye atlarsa indirme oraya öncelik verir.
- **Siteye göre klasör:** Ayarlar'dan veya link eklerken klasör değiştirilince çıkan kutudan.
- **Daha önce indirdin uyarısı:** listeden silinen indirmeler de hatırlanır. Adresler okunur halde saklanmaz, yalnızca özeti tutulur.
- **Aylık özet:** ay ay dosya sayısı, boyut, türler ve siteler. Geçmiş temizlenebilir.
- **Dosyayı denetle:** arşiv, video ve ses kendi içinden denetlenir; ötekiler sitenin verdiği MD5/SHA koduyla karşılaştırılır.
- **Bitince kapat:** alttaki güç düğmesi. 60 saniye geri sayar, vazgeçilebilir; her seferinde yeniden seçilir.

Düzeltilen hata: gamescope kullanan geliştirme araçları oyun sanılıp indirmeleri yavaşlatıyordu.

Denetim: 164 test, ASan/UBSan ve TSan temiz; Zen, Firefox ve Chrome'da 0 hata. Gerçek YouTube altyazısı indi.
İnerken izleme, dizini sonda duran gerçek bir mp4'ü indirme sürerken ffmpeg ile açarak denendi.

Denenmeyenler: bilgisayarın gerçekten kapanması (testlerde bilerek engelli), Haruna/mpv/VLC pencereleri, gerçek bir listenin baştan sona inmesi.

Sınırlar: YouTube gibi görüntüsü ve sesi ayrı inen videolar bitmeden izlenemez. Dizini sonda olan tek parça video sayfalarında oynatıcı
bitişi bekleyebilir. MP4/MKV denetimi büyük hasarı bulur, çok küçük görüntü bozukluğunu kaçırabilir.

Ek (eklenti 0.5.1): video simgesi, video oynarken fare 2,5 sn durunca soluklaşıp kaybolur; fare oynayınca, video durunca veya menü açıkken görünür.

Ek: "Bitince kapat", KDE yavaş yanıt verince bilgisayarı artık zorla kapatmaz. Kapatma iptal edilince KDE servisinin kapandığı yalıtılmış ortamda doğrulandı.
