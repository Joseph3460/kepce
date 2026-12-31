"""Kurulu Kepçe'yi Windows'ta gerçek Firefox ile dener. Yalnızca atılacak bir makinede (CI) çalıştır:
kullanıcının gerçek Kepçe ayarını değiştirir. Kullanım: e2e_windows.py KURULU_BIN_KLASORU [TARAYICI_EXE]"""
import base64
import json
import os
import subprocess
import sys
import tempfile
import threading
import queue
from pathlib import Path

from marionette import Marionette, wait

assert os.environ.get("CI"), "yalnızca CI'da çalışır"
ROOT, bin_dir = Path(__file__).resolve().parent.parent, Path(sys.argv[1])
exe = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(r"C:\Program Files\Mozilla Firefox\firefox.exe")
home = Path(tempfile.mkdtemp())
down, kepce_dir, site, profile = (home / n for n in ("tarayici", "Kepçe İndirilenler", "site", "profil"))
for d in (down, kepce_dir, site, profile):
    d.mkdir()
config = Path(os.environ["LOCALAPPDATA"], "kepce/kepce.conf")
config.parent.mkdir(parents=True, exist_ok=True)
config.write_text(f"[General]\nklasor={kepce_dir.as_posix()}\nkategoriKlasorleri=false\n", encoding="utf-8")
failures = 0


def check(ok, what):
    global failures
    failures += not ok
    print("TAMAM" if ok else "HATA", what, flush=True)


server = subprocess.Popen([sys.executable, ROOT / "tests/server.py"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
base = f"http://127.0.0.1:{server.stdout.readline().strip()}"
ff = [bin_dir / "ffmpeg.exe", "-loglevel", "error"]
subprocess.run([*ff, "-f", "lavfi", "-i", "testsrc=size=640x360:rate=25:duration=4", "-f", "lavfi", "-i", "sine=duration=4", "-c:v", "libx264",
                "-pix_fmt", "yuv420p", "-shortest", site / "film.mp4"], check=True)
subprocess.run([*ff, "-i", "film.mp4", "-c", "copy", "-hls_time", "1", "-hls_list_size", "0", "yayin.m3u8"], check=True, cwd=site)
(site / "yayin.html").write_text("<!doctype html><meta charset='utf-8'><title>Deneme: yayını?</title><body style='margin:0'>"
                                 "<video style='width:640px;height:360px' src='yayin.m3u8'></video>", encoding="utf-8")
web = subprocess.Popen([sys.executable, "-u", "-m", "http.server", "0", "--bind", "127.0.0.1", "-d", site], stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True)
web_base = "http://127.0.0.1:" + web.stdout.readline().split(" port ")[1].split()[0]

class Firefox:
    def __init__(self):
        prefs = {"browser.download.folderList": 2, "browser.download.dir": str(down), "marionette.port": 28282, "app.update.enabled": False,
                 "browser.shell.checkDefaultBrowser": False, "datareporting.policy.dataSubmissionEnabled": False,
                 "browser.aboutwelcome.enabled": False, "browser.startup.page": 0, "browser.startup.homepage": "about:blank",
                 "browser.newtabpage.enabled": False}
        (profile / "user.js").write_text("".join(f"user_pref({json.dumps(k)}, {json.dumps(v)});\n" for k, v in prefs.items()))
        self.p = subprocess.Popen([exe, "--headless", "--marionette", "--no-remote", "--profile", profile],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.m = Marionette(28282)
        self.m.call("WebDriver:NewSession", capabilities={"alwaysMatch": {"pageLoadStrategy": "none"}})
        self.m.call("Addon:Install", path=str(bin_dir.parent / "share/kepce/eklenti/kepce-firefox.xpi"), temporary=True)

    def go(self, url):
        self.m.call("WebDriver:ExecuteScript", script=f"setTimeout(() => location.href = {json.dumps(url)}, 50)", args=[])

    def click(self, x, y):
        steps = [{"type": "pointerMove", "x": x - 3, "y": y, "duration": 0}, {"type": "pause", "duration": 150},
                 {"type": "pointerMove", "x": x, "y": y, "duration": 0}, {"type": "pointerDown", "button": 0}, {"type": "pointerUp", "button": 0}]
        self.m.call("WebDriver:PerformActions",
                    actions=[{"type": "pointer", "id": "fare", "parameters": {"pointerType": "mouse"}, "actions": steps}])

    def width(self):
        return self.m.call("WebDriver:ExecuteScript", script="return innerWidth", args=[])["value"]

    def close(self):
        self.p.terminate()


class Chromium:
    def __init__(self):
        (profile / "Default").mkdir()
        (profile / "Default/Preferences").write_text(json.dumps({"download": {"default_directory": str(down)}}))
        self.p = subprocess.Popen(["node", ROOT / "tests/cdp_pipe.mjs", exe, *([] if os.environ.get("PENCERELI") else ["--headless=new"]), "--no-first-run", f"--user-data-dir={profile}",
                                   "--remote-debugging-pipe", "--enable-unsafe-extension-debugging", "about:blank"],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8")
        self.n, self.replies = 0, queue.Queue()
        threading.Thread(target=lambda: [self.replies.put(json.loads(line)) for line in self.p.stdout], daemon=True).start()
        print("sürüm", self.call("Browser.getVersion")["product"], flush=True)
        self.call("Extensions.loadUnpacked", path=str(bin_dir.parent / "share/kepce/eklenti/chrome"))

    def call(self, method, session=None, **params):
        self.n += 1
        self.p.stdin.write(json.dumps({"id": self.n, "method": method, "params": params} | ({"sessionId": session} if session else {})) + "\n")
        self.p.stdin.flush()
        while True:
            reply = self.replies.get(timeout=30)
            if reply.get("id") == self.n:
                if "error" in reply:
                    raise RuntimeError(reply["error"])
                return reply["result"]

    def go(self, url):
        page = self.call("Target.createTarget", url=url)
        self.page = page["targetId"]
        self.call("Target.activateTarget", targetId=self.page)

    def click(self, x, y):
        session = self.call("Target.attachToTarget", targetId=self.page, flatten=True)["sessionId"]
        for dx in (-3, 0):
            self.call("Input.dispatchMouseEvent", session, type="mouseMoved", x=x + dx, y=y)
            wait(lambda: False, 0.15)
        for kind in ("mousePressed", "mouseReleased"):
            self.call("Input.dispatchMouseEvent", session, type=kind, x=x, y=y, button="left", clickCount=1)

    def width(self):
        session = self.call("Target.attachToTarget", targetId=self.page, flatten=True)["sessionId"]
        return self.call("Runtime.evaluate", session, expression="innerWidth")["result"]["value"]

    def screenshot(self, path):
        session = self.call("Target.attachToTarget", targetId=self.page, flatten=True)["sessionId"]
        Path(path).write_bytes(base64.b64decode(self.call("Page.captureScreenshot", session)["data"]))

    def close(self):
        self.p.stdin.close()


b = Firefox() if exe.stem == "firefox" else Chromium()
wait(lambda: False, 2)
go, click = b.go, b.click


try:
    go(base + "/file.bin?type=application/zip&cd=attachment;%20filename=buyuk.zip&size=8000000&rate=1000000")
    target = kepce_dir / "buyuk.zip"
    if exe.stem == "vivaldi":  # Vivaldi indirmeden önce kendi penceresinde sorar
        wait(lambda: False, 4)
        for t in b.call("Target.getTargets")["targetInfos"]:
            if t["type"] == "app":
                session = b.call("Target.attachToTarget", targetId=t["targetId"], flatten=True)["sessionId"]
                pressed = b.call("Runtime.evaluate", session, userGesture=True, returnByValue=True, expression="""
                    (() => { const s = [...document.querySelectorAll('button, input[type=button], input[type=submit]')]
                      .find(e => (e.textContent || e.value).trim() === 'Save'); s?.click(); return !!s; })()""")["result"].get("value")
                print("  Vivaldi'nin sorusu onaylandı:", pressed, t["url"][-12:])
    check(wait(target.exists, 30), f"Kepçe kapalıyken {exe.stem} indirmesi Kepçe'ye geçti")
    check(target.exists() and target.stat().st_size == 8000000, "dosya tam")
    check(not any(down.iterdir()), "tarayıcıda kopya kalmadı")
    go(web_base + "/yayin.html")
    wait(lambda: False, 3)
    if isinstance(b, Chromium):
        b.screenshot(f"ekran-{exe.stem}.png")
    right = min(640, b.width())  # dar pencerede simge görünen kenara yaslanır
    click(right - 23, 23)
    wait(lambda: False, 1)
    click(right - 60, 62)
    check(wait(lambda: list(kepce_dir.glob("*.mp4")), 60), "video simgesi yt-dlp ile indirdi")
    if not list(kepce_dir.glob("*.mp4")):
        for f in Path(os.environ["LOCALAPPDATA"]).glob("**/kepce/videolar.json"):
            print(f, f.read_text(encoding="utf-8"))
        for f in kepce_dir.glob(".kepce-video-*/*"):
            print(" ", f, f.stat().st_size)
        print(subprocess.run(["powershell", "-c", "Get-CimInstance Win32_Process | ? Name -match 'yt-dlp|ffmpeg|kepce|ffprobe' | % { $_.ProcessId, $_.ParentProcessId, $_.CommandLine -join ' | ' }"],
                             capture_output=True, text=True).stdout)
    print("  inenler:", sorted(p.name for p in kepce_dir.iterdir()))
finally:
    b.close()
    web.terminate()
    server.stdin.close()
print("SONUÇ hata:", failures)
sys.exit(failures)
