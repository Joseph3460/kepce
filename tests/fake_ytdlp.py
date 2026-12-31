#!/usr/bin/env python3
"""yt-dlp taklidi. Davranışı adresin sonundaki sözcük belirler."""
import os
import sys
import time

args = sys.argv[1:]
url = args[-1]
assert args[-2] == "--", "adres '--' ardından gelmeli"
work = os.path.dirname(args[args.index("-o") + 1]) if "-o" in args else ""
with open(os.environ["FAKE_LOG"], "a", encoding="utf-8", newline="\n") as f:
    f.write("\t".join(args) + "\n")


def say(text):
    print(text, flush=True)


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
audio = "-x" in args
part = os.path.join(work, "yarim.part")
done = os.path.getsize(part) if os.path.exists(part) else 0
say("KEPCE-BASLIK|1500|Örnek / video".replace("/", "⧸"))
with open(part, "ab") as f:
    for n in range(done // 100, 10):
        f.write(b"x" * 100)
        f.flush()
        codecs = "none|mp4a" if "ayri" in url else "avc1|mp4a"
        total = "NA" if "canli" in url else 1000
        say(f"KEPCE|downloading|{(n + 1) * 100}|{total}|1000|5000.5|{codecs}|{part}")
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
