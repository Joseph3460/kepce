# 2. Aşama raporu: pencereli arayüz

Görüntüler: `asamalar/02-arayuz/`. Yalıtılmış sanal masaüstünde, yerel test sunucusuyla alındı.

- Boşta bellek (PSS, yazılımla çizim yapan sanal masaüstünde): 152 MB. Hedef 150 MB altıydı; gerçek ekran kartıyla ayrıca ölçülmeli.
- Boşta işlemci: 3 saniyede ölçülebilir kullanım yok.

Tasarımdan ayrılan noktalar:

1. "Sırada" yerine "Bekleyen" var; sıradakileri, duraklatılanları ve hatalıları birlikte gösterir.
2. Zamanlama 5. aşamaya bırakıldığı için alt çubukta henüz yok.
3. Kategorilerin klasörleri tek tek seçilemiyor; ana klasör ve "türüne göre ayır" seçeneği var.
