"""Kurulu Kepçe'yi Windows'ta gerçek Firefox ile dener. Yalnızca atılacak bir makinede (CI) çalıştır:
kullanıcının gerçek Kepçe ayarını değiştirir. Kullanım: e2e_windows.py KURULU_BIN_KLASORU"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from marionette import Marionette, wait

assert os.environ.get("CI"), "yalnızca CI'da çalışır"
ROOT, bin_dir = Path(__file__).resolve().parent.parent, Path(sys.argv[1])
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

prefs = {"browser.download.folderList": 2, "browser.download.dir": str(down), "marionette.port": 28282, "app.update.enabled": False,
         "browser.shell.checkDefaultBrowser": False, "datareporting.policy.dataSubmissionEnabled": False, "browser.aboutwelcome.enabled": False, "browser.startup.page": 0,
         "browser.startup.homepage": "about:blank", "browser.newtabpage.enabled": False}
(profile / "user.js").write_text("".join(f"user_pref({json.dumps(k)}, {json.dumps(v)});\n" for k, v in prefs.items()))
firefox = subprocess.Popen([r"C:\Program Files\Mozilla Firefox\firefox.exe", "--headless", "--marionette", "--no-remote", "--profile", profile],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
m = Marionette(28282)
m.call("WebDriver:NewSession", capabilities={"alwaysMatch": {"pageLoadStrategy": "none"}})
m.call("Addon:Install", path=str(bin_dir.parent / "share/kepce/eklenti/kepce-firefox.xpi"), temporary=True)
wait(lambda: False, 2)


def go(url):
    m.call("WebDriver:ExecuteScript", script=f"setTimeout(() => location.href = {json.dumps(url)}, 50)", args=[])


def click(x, y):
    steps = [{"type": "pointerMove", "x": x - 3, "y": y, "duration": 0}, {"type": "pause", "duration": 150},
             {"type": "pointerMove", "x": x, "y": y, "duration": 0}, {"type": "pointerDown", "button": 0}, {"type": "pointerUp", "button": 0}]
    m.call("WebDriver:PerformActions", actions=[{"type": "pointer", "id": "fare", "parameters": {"pointerType": "mouse"}, "actions": steps}])


try:
    go(base + "/file.bin?type=application/zip&cd=attachment;%20filename=buyuk.zip&size=8000000&rate=1000000")
    target = kepce_dir / "buyuk.zip"
    check(wait(target.exists, 30), "Kepçe kapalıyken Firefox indirmesi Kepçe'ye geçti")
    check(target.exists() and target.stat().st_size == 8000000, "dosya tam")
    check(not any(down.iterdir()), "tarayıcıda kopya kalmadı")
    go(web_base + "/yayin.html")
    wait(lambda: False, 3)
    click(617, 23)
    wait(lambda: False, 1)
    click(580, 62)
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
    firefox.terminate()
    web.terminate()
    server.stdin.close()
print("SONUÇ hata:", failures)
sys.exit(failures)
