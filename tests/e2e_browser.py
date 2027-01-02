#!/usr/bin/env python3
"""Eklentiyi gerçek tarayıcıda dener. tests/virtual_desktop.sh içinde, geçici HOME ile çalışır.
Kullanım: e2e_browser.py KEPCE_DERLEME_KLASORU zen-browser|firefox|google-chrome-stable"""
import atexit
import base64
import fcntl
import json
import os
import select
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

from marionette import Marionette, wait

ROOT = Path(__file__).resolve().parent.parent
build, browser = Path(sys.argv[1]).resolve(), sys.argv[2]
home = Path(tempfile.mkdtemp())
down, kepce_dir = home / "tarayici", home / "kepce"
for d in (down, kepce_dir, home / ".mozilla", home / ".config/mozilla", home / ".config/zen", home / ".config/google-chrome",
          home / ".config/kepce"):
    d.mkdir(parents=True, exist_ok=True)
(home / ".config/kepce/kepce.conf").write_text(f"[General]\nklasor={kepce_dir}\nkategoriKlasorleri=false\n")
for name in ("XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"):
    os.environ.pop(name, None)
os.environ |= {"HOME": str(home), "KEPCE_TEST": "1", "KEPCE_SOCKET": str(home / "soket"), "MOZ_ENABLE_WAYLAND": "1"}

server = subprocess.Popen([sys.executable, ROOT / "tests/server.py"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
base = f"http://127.0.0.1:{server.stdout.readline().strip()}"
failures = 0
started = []
PORT = 28280 if browser == "firefox" else 28281


def log():
    return json.load(urllib.request.urlopen(base + "/log"))


def check(ok, what):
    global failures
    failures += not ok
    print("TAMAM" if ok else "HATA", browser, what, flush=True)


class Firefox:
    def __init__(self):
        profile = home / "profil"
        profile.mkdir()
        prefs = {"browser.download.folderList": 2, "browser.download.dir": str(down), "marionette.port": PORT,
                 "browser.shell.checkDefaultBrowser": False, "datareporting.policy.dataSubmissionEnabled": False,
                 "app.update.enabled": False, "browser.startup.page": 0, "browser.startup.homepage": "about:blank",
                 "browser.newtabpage.enabled": False, "browser.aboutwelcome.enabled": False, "zen.welcome-screen.seen": True}
        (profile / "user.js").write_text("".join(f"user_pref({json.dumps(k)}, {json.dumps(v)});\n" for k, v in prefs.items()))
        self.p = subprocess.Popen([browser, "--headless", "--marionette", "--no-remote", "--profile", profile],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        started.append(self.p)
        self.m = Marionette(PORT)
        self.m.call("WebDriver:NewSession", capabilities={"alwaysMatch": {"pageLoadStrategy": "none"}})
        self.m.call("Addon:Install", path=str(ROOT / "extension/dist/kepce-firefox.xpi"), temporary=True)

    def go(self, url):  # Navigate, indirmeye dönüşen sayfanın yüklenmesini boşuna bekler
        self.script(f"setTimeout(() => location.href = {json.dumps(url)}, 50)")

    def script(self, code):
        self.m.call("WebDriver:ExecuteScript", script=code, args=[])

    def visit(self, url):
        self.go(url)
        time.sleep(2)

    def click(self, x, y, move_only=False):
        steps = [{"type": "pointerMove", "x": x - 3, "y": y, "duration": 0}, {"type": "pause", "duration": 150},
                 {"type": "pointerMove", "x": x, "y": y, "duration": 0}]
        if not move_only:
            steps += [{"type": "pointerDown", "button": 0}, {"type": "pointerUp", "button": 0}]
        self.m.call("WebDriver:PerformActions", actions=[{"type": "pointer", "id": "fare", "parameters": {"pointerType": "mouse"},
                                                          "actions": steps}])

    def screenshot(self, path):
        try:
            path.write_bytes(base64.b64decode(self.m.call("WebDriver:TakeScreenshot", full=False)["value"]))
        except RuntimeError:
            pass  # başka siteye ait çerçevenin içindeyken görüntü alınamaz

    def close(self):
        self.p.terminate()


class Chrome:
    def __init__(self):
        self.r, theirs = os.pipe()
        mine, self.w = os.pipe()
        # Chrome, varsayılan profil klasöründe uzaktan denetime izin vermez.
        profile = home / "chrome-profil"
        (profile / "Default").mkdir(parents=True)
        (profile / "NativeMessagingHosts").symlink_to(home / ".config/google-chrome/NativeMessagingHosts")
        (profile / "Default/Preferences").write_text(json.dumps({"download": {"default_directory": str(down)}}))

        def fds():
            a, b = fcntl.fcntl(mine, fcntl.F_DUPFD, 50), fcntl.fcntl(theirs, fcntl.F_DUPFD, 50)
            os.dup2(a, 3), os.dup2(b, 4)

        self.p = subprocess.Popen([browser, "--headless=new", "--no-first-run", "--password-store=basic", f"--user-data-dir={profile}",
                                   "--remote-debugging-pipe", "--enable-unsafe-extension-debugging", "about:blank"],
                                  preexec_fn=fds, close_fds=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        started.append(self.p)
        self.n, self.buffer = 0, b""
        os.close(theirs), os.close(mine)
        print("chrome sürümü", self.call("Browser.getVersion")["product"], flush=True)
        self.call("Extensions.loadUnpacked", path=str(ROOT / "extension/dist/chrome"))

    def call(self, method, session=None, **params):
        self.n += 1
        message = {"id": self.n, "method": method, "params": params} | ({"sessionId": session} if session else {})
        os.write(self.w, json.dumps(message).encode() + b"\0")
        while True:
            while b"\0" not in self.buffer:
                if not select.select([self.r], [], [], 20)[0]:
                    raise TimeoutError(method)
                self.buffer += os.read(self.r, 65536)
            line, self.buffer = self.buffer.split(b"\0", 1)
            reply = json.loads(line)
            if reply.get("id") == self.n:
                if "error" in reply:
                    raise RuntimeError(reply["error"])
                return reply["result"]

    def go(self, url):
        self.call("Target.createTarget", url=url)

    def script(self, code):
        page = self.call("Target.createTarget", url=base + "/log")
        session = self.call("Target.attachToTarget", targetId=page["targetId"], flatten=True)["sessionId"]
        time.sleep(1)
        self.call("Runtime.evaluate", session, expression=code, userGesture=True)

    def visit(self, url):
        page = self.call("Target.createTarget", url=url)
        self.page = self.call("Target.attachToTarget", targetId=page["targetId"], flatten=True)["sessionId"]
        time.sleep(2)

    def click(self, x, y, move_only=False):
        for dx in (-3, 0):
            self.call("Input.dispatchMouseEvent", self.page, type="mouseMoved", x=x + dx, y=y)
            time.sleep(0.15)
        for kind in () if move_only else ("mousePressed", "mouseReleased"):
            self.call("Input.dispatchMouseEvent", self.page, type=kind, x=x, y=y, button="left", clickCount=1)

    def screenshot(self, path):
        path.write_bytes(base64.b64decode(self.call("Page.captureScreenshot", self.page)["data"]))

    def close(self):
        self.p.terminate()


atexit.register(lambda: [p.terminate() for p in started if p.poll() is None])
kepce = subprocess.Popen([build / "app/kepce", "--background"])  # köprüyü tarayıcılara tanıtır
wait(lambda: (home / "soket").exists())
kepce.terminate()  # bundan sonra uygulamayı köprü kendisi açmalı
kepce.wait()
b = Chrome() if "chrome" in browser else Firefox()
time.sleep(2)

ZIP = "/file.bin?type=application/zip&cd=attachment;%20filename="
b.go(base + "/file.bin?size=20&type=text/html&setcookie=oturum%3Dgizli")  # siteye "giriş yap"
time.sleep(1)

b.go(base + ZIP + "buyuk.zip&size=8000000&rate=1000000")
check(wait(lambda: (kepce_dir / "buyuk.zip").exists(), 25), "Kepçe kapalıyken bile indirmeyi devraldı")
check((kepce_dir / "buyuk.zip").exists() and (kepce_dir / "buyuk.zip").stat().st_size == 8000000, "dosya tam")
check(not any("buyuk" in p.name for p in down.iterdir()), "tarayıcıda kopya kalmadı")
ours = [e for e in log() if "buyuk" in e["path"] and e["headers"].get("accept-encoding") == "identity"]
check(bool(ours) and all(e["headers"].get("cookie") == "oturum=gizli" for e in ours), "oturum çerezi iletildi")

b.go(base + ZIP + "kucuk.zip&size=1000")
check(wait(lambda: (down / "kucuk.zip").exists()), "küçük dosya tarayıcıda kaldı")

# Yalnızca tarayıcının ilk isteğine izin veren sunucu: Kepçe alamaz, tarayıcı sürdürmeli
b.go(base + ZIP + "tek.zip&size=6000000&rate=2000000&max_conn=1&over_status=403")
check(wait(lambda: (down / "tek.zip").exists() and (down / "tek.zip").stat().st_size == 6000000), "Kepçe alamayınca tarayıcı bitirdi")
check(not (kepce_dir / "tek.zip").exists(), "Kepçe'de iz kalmadı")

b.go(base + "/file.bin?size=20&type=text/html")
time.sleep(1)
b.script("const f=document.createElement('form');f.method='POST';f.action='%s';document.body.append(f);f.submit()"
         % (base + ZIP + "form.zip&size=3000000"))
check(wait(lambda: (down / "form.zip").exists()), "form yanıtı tarayıcıda kaldı")
time.sleep(1)
check(not (kepce_dir / "form.zip").exists(), "form yanıtına Kepçe karışmadı")

# Video düğmesi: gerçek oynatıcı sayfası, gerçek yt-dlp
site = home / "site"
site.mkdir()
subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc=size=640x360:rate=25:duration=4", "-f", "lavfi", "-i",
                "sine=duration=4", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", site / "film.mp4"], check=True)
subprocess.run(["ffmpeg", "-loglevel", "error", "-i", site / "film.mp4", "-c", "copy", "-hls_time", "1", "-hls_list_size", "0",
                site / "yayin.m3u8"], check=True)
page = "<!doctype html><meta charset='utf-8'><title>%s</title><body style='margin:0'><video style='width:640px;height:360px' src='%s'></video>"
(site / "dosya.html").write_text(page % ("Dosya", "film.mp4"))
subprocess.run(["ffmpeg", "-loglevel", "error", "-t", "1", "-i", site / "film.mp4", "-c", "copy", "-f", "hls", site / "reklam.m3u8"], check=True)
# yt-dlp'nin sayfaya bakarak bulamayacağı oynatıcı: adres parçalı, kaynak blob, araya reklam giriyor
(site / "gizli.html").write_text("""<!doctype html><meta charset='utf-8'><title>Gizli yayın</title><body style='margin:0'>
<video style='width:640px;height:360px'></video><script>
(async () => {
  await (await fetch(['yay', 'in.m3', 'u8'].join(''))).text();
  await (await fetch(['rek', 'lam.m3', 'u8'].join(''))).text();
  const film = await (await fetch(['fi', 'lm.m', 'p4'].join(''))).blob();
  document.querySelector('video').src = URL.createObjectURL(film);
})();</script>""")
# Sesi ayrı yayınlayan ama bunu CODECS ile belirtmeyen site: yt-dlp tek başına sessiz video indirir
for kind, name in (("v", "goruntu"), ("a", "ses")):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-i", site / "film.mp4", "-map", f"0:{kind}", "-c", "copy", "-hls_time", "1",
                    "-hls_list_size", "0", site / f"{name}.m3u8"], check=True)
(site / "en").mkdir()
subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "sine=frequency=2000:duration=4", "-c:a", "aac", "-hls_time", "1",
                "-hls_list_size", "0", site / "en/ses.m3u8"], check=True)
(site / "tr.vtt").write_text("WEBVTT\n\n00:01.000 --> 00:02.000\nMerhaba dünya\n")
(site / "ayri.m3u8").write_text("""#EXTM3U
#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="audio",NAME="Türkçe",LANGUAGE="tur",DEFAULT=YES,AUTOSELECT=YES,URI="ses.m3u8"
#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="audio",NAME="English [Original]",LANGUAGE="eng",DEFAULT=NO,AUTOSELECT=NO,URI="en/ses.m3u8"
#EXT-X-STREAM-INF:BANDWIDTH=4631072,RESOLUTION=640x360,AUDIO="audio"
goruntu.m3u8
""")
(site / "ayri.html").write_text((site / "gizli.html").read_text().replace("['yay', 'in.m3', 'u8']", "['ay', 'ri.m3', 'u8']"))
# "Altyazılı" seçilmiş: oynatıcı önce dublajı, sonra orijinal sesi ister ve altyazıyı gösterir
(site / "altyazili.html").write_text((site / "ayri.html").read_text().replace("</video>", "<track kind='subtitles' srclang='tr' label='Türkçe' src='tr.vtt'></video>")
    .replace("})();", """for (const u of ['ses.m3u8', 'en/ses.m3u8', 'en/ses0.ts']) await (await fetch(u)).arrayBuffer();
  document.querySelector('track').track.mode = 'showing';
})();"""))
(site / "yayin.html").write_text(page % ("Deneme yayını", "yayin.m3u8"))
hidden = (site / "gizli.html").read_text()
fetches = lambda *urls: "".join(f"  await (await fetch('{u}')).arrayBuffer();\n" for u in urls)
start = "  await (await fetch(['yay', 'in.m3', 'u8'].join(''))).text();\n"
assert start in hidden
# Ana liste hiç görülmüyor; son istenen, sesin listesi
(site / "anasiz.html").write_text(hidden.replace(start, fetches("goruntu.m3u8", "ses.m3u8")))
# Dublaj görüntünün içinde, orijinal ses ayrı; ikisi de dinlenmiş olabilir
(site / "gomulu.m3u8").write_text((site / "ayri.m3u8").read_text().replace(',URI="ses.m3u8"', "").replace("goruntu.m3u8", "yayin.m3u8"))
(site / "gomulu.html").write_text(hidden.replace(start, fetches("gomulu.m3u8", "yayin.m3u8", "en/ses.m3u8", "en/ses0.ts")))
# Önce dublajlı yayın, yüzlerce istek, sonra "altyazılı"ya geçiş
(site / "orijinal.m3u8").write_text("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1,RESOLUTION=640x360\nyayin.m3u8\n")
(site / "degisen.html").write_text(hidden.replace(start, fetches("ayri.m3u8", "ses.m3u8") +
                                   "  for (let i = 0; i < 300; i++) await (await fetch('tr.vtt?' + i)).text();\n" + fetches("orijinal.m3u8")))
web = subprocess.Popen([sys.executable, "-m", "http.server", "0", "--bind", "127.0.0.1", "-d", site], stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True, env=os.environ | {"PYTHONUNBUFFERED": "1"})
started.append(web)
web_base = "http://127.0.0.1:" + web.stdout.readline().split(" port ")[1].split()[0]
(site / "cerceve.html").write_text("<!doctype html><meta charset='utf-8'><title>Dış sayfa</title><body style='margin:0'><iframe style='border:0;width:700px;height:420px' "
                                   f"src='{web_base.replace('127.0.0.1', 'localhost')}/gizli.html'></iframe>")


def finished(ext):
    return [p for p in kepce_dir.iterdir() if p.suffix == ext and p.stat().st_size > 1000]


ICON, FIRST = (617, 23), (580, 62)  # simge ve altındaki menünün ilk satırı
NOW, CLIP = (598, 109), (540, 145)  # bölüm panelinde "Son: şu an" ve "Bölümü indir"


def download_from(name, what, shot=False, then=(), first=None):
    for p in finished(".mp4"):
        p.unlink()
    b.visit(web_base + "/" + name)
    if name == "cerceve.html" and isinstance(b, Firefox):  # Marionette başka sürecin çerçevesine tıklama iletmez
        b.m.call("WebDriver:SwitchToFrame", id=0)
    b.click(*ICON)
    time.sleep(0.5)
    b.screenshot(ROOT / "build" / f"video-menu-{Path(browser).name}-{name}.png")
    if shot:
        b.screenshot(ROOT / "build" / f"video-{Path(browser).name}.png")
    b.click(*(first or FIRST))
    time.sleep(1.5)
    for n, place in enumerate(then):
        b.screenshot(ROOT / "build" / f"ses-sor{n}-{Path(browser).name}.png")
        b.click(*place)
        time.sleep(1.5)
    b.screenshot(ROOT / "build" / f"video-sonra-{Path(browser).name}-{name}.png")
    ok = wait(lambda: finished(".mp4"), 15)
    jobs = home / ".local/state/kepce/videolar.json"
    for j in json.loads(jobs.read_text()) if jobs.exists() else []:
        print("  kayıt", name, {k: j[k] for k in ("url", "media", "state", "note", "path")}, flush=True)
    if not ok:
        b.screenshot(ROOT / "build" / f"video-hata-{Path(browser).name}-{name}.png")
    check(ok, what)
    if ok:
        length = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", finished(".mp4")[0]],
                                capture_output=True, text=True).stdout
        check(3.5 < float(length) < 4.6, f"{what}: doğru video ({length.strip()} sn, {finished('.mp4')[0].name})")
        streams = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=codec_type", "-of", "csv=p=0", finished(".mp4")[0]],
                                 capture_output=True, text=True).stdout
        check("video" in streams and "audio" in streams, f"{what}: görüntü ve ses var")


download_from("dosya.html", "düz video")
download_from("yayin.html", "akış (HLS)", shot=True)
download_from("gizli.html", "gizli oynatıcı")
download_from("ayri.html", "sesi ayrı yayın", then=[(580, 99)])  # hiçbir ses çalınmadı, o yüzden sorar
download_from("altyazili.html", "altyazılı seçim")
info = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=codec_type:stream_tags=language", "-of", "csv=p=0", finished(".mp4")[0]],
                      capture_output=True, text=True).stdout.split() if finished(".mp4") else []
check("audio,eng" in info and "subtitle,tur" in info, f"seçili ses ve altyazı indi ({info})")
# Kepçe İngilizceyi anlasa bile kullanıcı menüden Türkçeyi seçer
download_from("altyazili.html", "menüden seçilen ses", first=(560, 283), then=[(580, 99), (580, 99)])
info = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=codec_type:stream_tags=language", "-of", "csv=p=0", finished(".mp4")[0]],
                      capture_output=True, text=True).stdout.split() if finished(".mp4") else []
check("audio,tur" in info, f"menüden seçilen dil indi ({info})")
download_from("gizli.html", "aynı sitede sonraki sayfa")  # süresi aynı; önceki sayfanın yayını karışmamalı
last = json.loads((home / ".local/state/kepce/videolar.json").read_text())[-1]["media"]
check(last.endswith("yayin.m3u8"), f"önceki sayfanın yayını karışmadı ({last.rsplit('/', 1)[-1]})")
b.visit(web_base + "/gizli.html")
b.click(*ICON)
time.sleep(0.5)
b.click(560, 283)
time.sleep(1.5)
b.screenshot(ROOT / "build" / f"tek-ses-{Path(browser).name}.png")
download_from("anasiz.html", "ana listesi görülmeyen yayın")
download_from("gomulu.html", "sorulan ses", then=[(580, 136)])  # "Hangi sesle insin?" altında ikinci satır
info = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=codec_type:stream_tags=language", "-of", "csv=p=0", finished(".mp4")[0]],
                      capture_output=True, text=True).stdout.split() if finished(".mp4") else []
check("audio,eng" in info, f"dublaj yerine seçilen ses indi ({info})")
download_from("degisen.html", "sonradan açılan yayın")
last = json.loads((home / ".local/state/kepce/videolar.json").read_text())[-1]["media"]
check(last.endswith("orijinal.m3u8"), f"son seçilen yayın indi ({last.rsplit('/', 1)[-1]})")

# Simge oynatıcının düğmeleri gibi kaybolur (siyah video üstünde yeşil aranır)
subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "color=black:size=640x360:rate=25:duration=60", "-pix_fmt", "yuv420p",
                site / "siyah.mp4"], check=True)
(site / "siyah.html").write_text(page.replace("<video ", "<video autoplay muted loop ") % ("Siyah", "siyah.mp4") +
    # Kick gibi: asıl videonun üstünde boş ve saydam ikinci bir video durur
    "<div style='opacity:0;pointer-events:none'><video style='position:fixed;left:0;top:0;width:400px;height:225px'></video></div>")


def icon_visible(tag, x=617):
    shot = ROOT / "build" / f"simge-{Path(browser).name}-{tag}.png"
    b.screenshot(shot)
    r, g, bl = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", shot, "-vf", f"crop=1:1:{x}:11", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                              capture_output=True, check=True).stdout
    return g > 60 and g > r + 30


b.visit(web_base + "/siyah.html")
b.click(300, 200, move_only=True)
time.sleep(0.6)
check(icon_visible("hareket"), "fare oynayınca simge görünüyor")
check(not icon_visible("saydam", 377), "saydam videoya simge konmadı")
time.sleep(3.5)
check(not icon_visible("bekleme"), "video oynarken fare durunca simge kayboldu")
b.click(320, 210, move_only=True)
time.sleep(0.6)
check(icon_visible("yine"), "fare oynayınca simge geri geldi")
b.click(*ICON)
time.sleep(3.5)
check(icon_visible("menu"), "menü açıkken simge kaybolmadı")
download_from("cerceve.html", "başka sitenin gömülü oynatıcısı")

# Bölüm: videoyu sar, "Şu an" ile başı ve sonu işaretle.
for p in finished(".mp4"):
    p.unlink()
b.visit(web_base + "/gizli.html")
run_in_page = b.script if isinstance(b, Firefox) else lambda code: b.call("Runtime.evaluate", b.page, expression=code)
seek = lambda t: (run_in_page(f"document.querySelector('video').pause(); document.querySelector('video').currentTime = {t};"), time.sleep(0.6))
seek(1)
b.click(*ICON)
time.sleep(0.4)
b.click(560, 246)  # Bir bölümünü indir…
time.sleep(0.4)
b.click(200, 300)  # sayfaya tıklamak paneli kapatmamalı
seek(3)
b.click(*NOW)
time.sleep(0.4)
b.screenshot(ROOT / "build" / f"video-bolum-{Path(browser).name}.png")
b.click(*CLIP)
ok = wait(lambda: finished(".mp4"), 20)
b.screenshot(ROOT / "build" / f"video-bolum-sonra-{Path(browser).name}.png")
check(ok, "videonun bir bölümü")
if ok:
    length = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", finished(".mp4")[0]],
                                  capture_output=True, text=True).stdout)
    check(1.9 < length < 2.2, f"bölüm 2 saniye ({length} sn, {finished('.mp4')[0].name})")
check(not list(kepce_dir.glob(".kepce-video-*")), "geçici klasör temizlendi")
check(not list(home.glob(".local/state/kepce/cerez-*")), "çerez dosyası silindi")

b.close()
for proc in Path("/proc").glob("[0-9]*"):  # yalnızca bu denemenin köprüyle açılan Kepçe'si
    try:
        if os.readlink(proc / "exe") == str(build / "app/kepce") and f"KEPCE_SOCKET={home}/soket".encode() in (proc / "environ").read_bytes():
            os.kill(int(proc.name), 15)
    except OSError:
        pass
server.stdin.close()
print("SONUÇ", browser, "hata:", failures, flush=True)
sys.exit(bool(failures))
