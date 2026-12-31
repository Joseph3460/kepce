# Kepçe geliştirme notları

## Bilgisayarı kapatma servisi

- `org.kde.Shutdown` servisine `qdbus6`, `busctl` veya benzeriyle **hiç dokunma**, yalnızca bakmak için bile. D-Bus servisi uyandırır, açık kalır ve
  kullanıcının kapat düğmeleri çalışmaz (31 Aralık 2026'da oldu).
- Arayüzü öğrenmek için `strings /usr/bin/plasma-shutdown` veya `/usr/share/dbus-1/interfaces/` yeterli.
- Denemek gerekiyorsa `bwrap --unshare-all --tmpfs /run` içinde `dbus-run-session` kullan. Testler `KEPCE_TEST=1` ile çalışır.
- Takılırsa çözüm (bilgisayarı kapatmaz): `systemctl --user stop 'dbus-*org.kde.Shutdown@*.service'`
