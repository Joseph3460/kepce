#!/usr/bin/env python3
"""yt-dlp taklidi. Davranışı adresin sonundaki sözcük belirler."""
import os
import sys
import time

args = sys.argv[1:]
state = os.environ.get("FAKE_VERSION", "")  # kurulu sürümün yazdığı dosya
if args == ["--version"]:
    print(open(state).read().strip())
    sys.exit(0)
if "-U" in args:
    program, mode = os.environ["KEPCE_YTDLP"], os.environ["FAKE_UPDATE"]
    time.sleep(0.3)
    if mode == "bozuk":  # inen dosya çalışmıyor
        os.rename(program, program + ".old")
        with open(program, "w") as f:
            f.write("bozuk")
    if mode == "ok":
        with open(state, "w") as f:
            f.write("2027.01.05")
    sys.exit(1 if mode == "ag" else 0)
url = args[-1]
assert args[-2] == "--", "adres '--' ardından gelmeli"
work = os.path.dirname(args[args.index("-o") + 1]) if "-o" in args else ""
# Windows'ta iki süreç aynı anda sona ekleyince satırlardan biri kaybolur; sırayla yazılır.
lock = os.environ["FAKE_LOG"] + ".kilit"
for _ in range(500):
    try:
        os.close(os.open(lock, os.O_CREAT | os.O_EXCL))
        break
    except OSError:
        time.sleep(0.01)
with open(os.environ["FAKE_LOG"], "a", encoding="utf-8", newline="\n") as f:
    f.write("\t".join(args) + "\n")
os.remove(lock)


def say(text):
    print(text, flush=True)


if url.endswith("eskimis") and open(state).read() != "2027.01.05":
    print("ERROR: [site] 1: Unable to extract player response", file=sys.stderr)
    sys.exit(1)
for word, error in (("drm", "This video is DRM protected"), ("desteksiz", "Unsupported URL: x"),
                    ("atlamasiz", "ffmpeg exited with code 183"), ("giris", "Sign in to confirm your age"), ("ag", "Unable to download webpage: timed out")):
    if url.endswith(word):
        print("WARNING: önemsiz\nERROR: [site] 1: " + error, file=sys.stderr)
        sys.exit(1)
if "-J" in args:
    import json
    names = [("Birinci", 61), ("İkinci / bölüm", 3700), ("[Private video]", 0), ("Üçüncü", None)]
    print(json.dumps({"title": "Ders: listesi", "entries": [
        {"url": f"https://video.test/{i}", "title": t, "duration": d} for i, (t, d) in enumerate(names)] + [{"url": "file:///etc/passwd", "title": "kötü"}]}))
    sys.exit(0)
if "--skip-download" in args:
    langs = [] if url.endswith("altyazisiz") else ["en"] if url.endswith("ingilizce") else ["en", "tr"]
    for lang in langs:
        with open(os.path.join(work, f"Örnek video.{lang}.srt"), "w") as f:
            f.write("1\n00:00:01,000 --> 00:00:02,000\nmerhaba\n")
    sys.exit(1 if url.endswith("ingilizce") else 0)
if "sessiz" in url:  # görüntüsü ve sesi ayrı, biçimleri yazılmamış yayın
    import subprocess
    sound = args[args.index("-f") + 1].startswith("ba")
    if sound and url.endswith(("yok", "kopuk")):
        print("ERROR: [generic] x: " + ("Requested format is not available" if url.endswith("yok") else "timed out"), file=sys.stderr)
        sys.exit(1)
    final = args[args.index("-o") + 1].replace("%(title).150B", "Sessiz ⧸ video").replace("%(ext)s", "m4a" if sound else "mp4")
    source = ["sine=duration=1"] if sound else ["testsrc=size=64x64:duration=1", "-pix_fmt", "yuv420p"]
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", *source, final], check=True)
    say("KEPCE-DOSYA|" + final)
    sys.exit(0)
if "/hls/" in url:  # adı ne içerdiğini söyler: g görüntü, s ses, gs ikisi; "ek" varsa ayrıca seçilebilir sesler
    import subprocess
    name, form = url.rsplit("/", 1)[1], args[args.index("-f") + 1]
    only = form.startswith("ba")
    if only and "ek" not in name and not form.endswith("/b"):
        print("ERROR: [generic] x: Requested format is not available", file=sys.stderr)
        sys.exit(1)
    kind = "s" if only and "ek" in name else name.split("-")[0]
    final = args[args.index("-o") + 1].replace("%(title).150B", "Sayfa").replace("%(ext)s", "mp4")
    inputs = (["-f", "lavfi", "-i", "testsrc=size=64x64:duration=1"] if "g" in kind else []) + (
        ["-f", "lavfi", "-i", "sine=duration=1"] if "s" in kind else [])
    language = ["-metadata:s:a:0", "language=" + ("eng" if only else "tur")] if "s" in kind else []
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *inputs, "-pix_fmt", "yuv420p", *language, final], check=True)
    say("KEPCE-DIL|" + ("eng" if only else "tur"))
    say("KEPCE-DOSYA|" + final)
    sys.exit(0)
audio = "-x" in args
part = os.path.join(work, "yarim.part")
done = os.path.getsize(part) if os.path.exists(part) else 0
say(f"KEPCE-BASLIK|{'NA' if 'tahmin' in url else 1500}|Örnek / video".replace("/", "⧸"))
with open(part, "ab") as f:
    for n in range(done // 100, 10):
        f.write(b"x" * 100)
        f.flush()
        codecs = "none|mp4a" if "ayri" in url else "avc1|mp4a"
        total = "NA" if "canli" in url or "tahmin" in url else 1000
        estimate = 9000 if "tahmin" in url and n == 0 else 1000  # ilk tahmin çok yüksek
        say(f"KEPCE|downloading|{(n + 1) * 100}|{total}|{estimate}|5000.5|{codecs}|{part}")
        time.sleep(0.5 if "yavas" in url else 0.01)
say("KEPCE|finished|1000|1000|NA|NA")
say("KEPCE|downloading|250|500|NA|NA")
say("KEPCE|finished|500|500|NA|NA")
final = os.path.join(work, "Örnek ⧸ video" + (".mp3" if audio else ".mp4"))
if "--download-sections" in args and not url.endswith("disinda"):  # aralık videonun içindeyse gerçek, yoksa boş dosya
    import subprocess
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "sine=duration=1", final], check=True)
else:
    os.rename(part, final)
say("KEPCE-DOSYA|" + final)
