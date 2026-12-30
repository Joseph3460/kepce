# 5. Aşama raporu: saatli indirme

- Tek dosya: "Link ekle"de veya listede sağ tıkla saat verilir. Geçmiş saat yarını anlatır.
- İndirme saatleri: yalnızca verilen aralıkta iner. Gece yarısını aşan aralık (23:00–07:00) olur.
- Elle başlatılan ve kendi saati olan indirme, indirme saatlerinden önce gelir.
- Devam desteği olmayan dosya aralık bitince kesilmez, inmeye devam eder; yoksa inen kısım boşa giderdi.
- Kepçe o saatte kapalıysa indirme, Kepçe açılınca başlar. Bilgisayar uykudan uyandırılmaz.

Denetim: 96 test, bellek (ASan/UBSan) ve iş parçacığı (TSan) denetimi temiz; pencere tıklamaları ve üç tarayıcıda 19'ar deneme geçti.
Saatler testlerde yapay saatle ilerletildi; gerçek saatle bir gece denemesi yapılmadı.

Yolda bulunanlar:
- Bekleyecek indirme önce başlayıp sonra durduruluyordu; küçük dosya bu arada inebiliyordu. Artık hiç bağlanmıyor.
- Kepçe saat dışında açılınca yarım kalan indirmeler kısa süre başlayabiliyordu. Düzeldi.
- Kurulu Qt 6.12.1'de `QString == "ASCII dışı metin"` farklı metinlere eşit diyebiliyor. Testlerde `QString(...)` kullanılır.
