#!/usr/bin/env python3
"""yt-dlp taklidi. Davranışı adresin sonundaki sözcük belirler."""
import os
import sys
import time

args = sys.argv[1:]
url = args[-1]
assert args[-2] == "--", "adres '--' ardından gelmeli"
template = args[args.index("-o") + 1]
work = os.path.dirname(template)
with open(os.environ["FAKE_LOG"], "a") as f:
    f.write("\t".join(args) + "\n")


def say(text):
    print(text, flush=True)


for word, error in (("drm", "This video is DRM protected"), ("desteksiz", "Unsupported URL: x"),
                    ("atlamasiz", "ffmpeg exited with code 183"), ("giris", "Sign in to confirm your age"), ("ag", "Unable to download webpage: timed out")):
    if url.endswith(word):
        print("WARNING: önemsiz\nERROR: [site] 1: " + error, file=sys.stderr)
        sys.exit(1)
audio = "-x" in args
part = os.path.join(work, "yarim.part")
done = os.path.getsize(part) if os.path.exists(part) else 0
say("KEPCE-BASLIK|1500|Örnek / video".replace("/", "⧸"))
with open(part, "ab") as f:
    for n in range(done // 100, 10):
        f.write(b"x" * 100)
        f.flush()
        say(f"KEPCE|downloading|{(n + 1) * 100}|1000|NA|5000.5")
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
