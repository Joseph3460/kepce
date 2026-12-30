# 3. Aşama raporu: tarayıcı eklentisi

Zen 1.27.1b, Firefox 162 ve Chrome 159'da, geçici profillerle ve yerel sunucuyla uçtan uca denendi; her birinde 9 denemenin 9'u geçti:
Kepçe kapalıyken devralma, dosyanın tam inmesi, tarayıcıda kopya kalmaması, oturum çerezi, küçük dosya, Kepçe'nin alamadığı dosya (2), form yanıtı (2).

- Zen köprü kaydını buldu; tasarımdaki belirsizlik kapandı. Kayıt hem `~/.mozilla` hem `~/.config/zen` ve `~/.config/mozilla` altına yazılır.
- Denenmedi: Free Download Manager eklentisi aynı anda açıkken davranış, sağ tık menüsü, gerçek siteler.
