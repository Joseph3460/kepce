#!/usr/bin/env python3
"""Kurulmuş paketi dener: uygulama açılıyor mu, tarayıcı köprüsü gerçekten dosya indiriyor mu?"""
import hashlib, http.server, json, os, pathlib, shutil, struct, subprocess, sys, tempfile, threading, time

hata = 0
def denetle(iyi, ad):
    global hata
    hata += not iyi
    print("TAMAM" if iyi else "HATA ", ad, flush=True)

for program in ("kepce", "kepce-host", "kepce-cli", "yt-dlp", "ffmpeg", "ffprobe", "node", "bsdtar"):
    denetle(shutil.which(program), program + " kurulu")
for dosya in ("kepce/eklenti/kepce-firefox.xpi", "kepce/eklenti/chrome/manifest.json", "applications/io.github.joseph3460.Kepce.desktop"):
    denetle(pathlib.Path("/usr/share", dosya).is_file(), dosya)

ev = pathlib.Path(tempfile.mkdtemp())
(ev / ".mozilla").mkdir()
(ev / "run").mkdir(mode=0o700)
env = {k: v for k, v in os.environ.items() if not k.startswith("XDG_")}
env |= {"HOME": str(ev), "XDG_RUNTIME_DIR": str(ev / "run"), "KEPCE_TEST": "1", "QT_QPA_PLATFORM": "offscreen",
        "QT_QUICK_BACKEND": "software", "LANG": "C.UTF-8"}

veri = os.urandom(3_000_000)
class Sunucu(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length", str(len(veri)))
        self.end_headers()
        self.wfile.write(veri)
sunucu = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Sunucu)
threading.Thread(target=sunucu.serve_forever, daemon=True).start()

gunluk = open(ev / "gunluk.txt", "w+")
kepce = subprocess.Popen(["kepce"], env=env, stdout=gunluk, stderr=gunluk)
def kopru(ileti):
    m = json.dumps(ileti).encode()
    cikti = subprocess.run(["kepce-host"], input=struct.pack("I", len(m)) + m, capture_output=True, env=env, timeout=40).stdout
    return json.loads(cikti[4:] or b"{}")
time.sleep(4)
denetle(kepce.poll() is None, "uygulama açık duruyor")
yanit = kopru({"type": "download", "url": f"http://127.0.0.1:{sunucu.server_port}/deneme.bin", "size": len(veri)})
denetle(yanit.get("ok"), f"köprü indirmeyi aldı {yanit}")
ozet, bulunan = hashlib.sha256(veri).digest(), []
for _ in range(40):
    bulunan = [p for p in ev.rglob("deneme.bin") if hashlib.sha256(p.read_bytes()).digest() == ozet]
    if bulunan: break
    time.sleep(0.5)
denetle(bulunan, "dosya eksiksiz indi")
kayit = list(ev.glob(".mozilla/native-messaging-hosts/*.json"))
denetle(kayit and json.loads(kayit[0].read_text())["path"] == "/usr/bin/kepce-host", "tarayıcıya tanıtıldı")
kepce.terminate()
kepce.wait(10)
gunluk.seek(0)
metin = gunluk.read()
kotu = [s for s in metin.splitlines() if "qrc:" in s or "is not installed" in s or "module" in s.lower()]
denetle(not kotu, "arayüz hatasız yüklendi")
print(metin[-3000:])
sys.exit(hata > 0)
