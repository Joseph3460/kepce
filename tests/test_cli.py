#!/usr/bin/env python3
"""kepce-cli testleri. Kullanım: test_cli.py KEPCE_CLI"""
import os
import signal
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.request
from pathlib import Path

CLI = os.path.abspath(sys.argv.pop(1))
SERVER = Path(__file__).with_name("server.py")
SIZE = 3_000_000


def body(size, seed=0):
    return bytes((i * 31 + (i >> 8) * 17 + (i >> 16) * 13 + seed) & 0xFF for i in range(size))


WINDOWS = sys.platform == "win32"
STOP = signal.CTRL_BREAK_EVENT if WINDOWS else signal.SIGINT  # Windows başka sürece Ctrl+C gönderemez
NEW_GROUP = subprocess.CREATE_NEW_PROCESS_GROUP if WINDOWS else 0


class CliTest(unittest.TestCase):
    def setUp(self):
        self.server = subprocess.Popen([sys.executable, SERVER], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.base = f"http://127.0.0.1:{self.server.stdout.readline().strip()}/file.bin?"
        self.tmp = tempfile.TemporaryDirectory()
        self.out = Path(self.tmp.name, "out")
        self.args = [CLI, "-d", str(self.out), "--db", str(Path(self.tmp.name, "k.db"))]

    def tearDown(self):
        self.server.stdin.close()
        self.server.wait()
        self.server.stdout.close()
        self.tmp.cleanup()

    def run_cli(self, *args):
        return subprocess.run([*self.args, *args], capture_output=True, text=True, timeout=30)

    def test_two_files(self):
        r = self.run_cli(self.base + f"size={SIZE}&seed=1", self.base + f"size={SIZE}&seed=2")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual({p.read_bytes() for p in self.out.iterdir()}, {body(SIZE, 1), body(SIZE, 2)})
        self.assertEqual(len(r.stdout.splitlines()), 2, r.stdout)
        self.assertNotIn("\r", r.stdout)

    def test_output_name(self):
        r = self.run_cli("-o", "ad.bin", "-n", "2", self.base + "size=10")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([p.name for p in self.out.iterdir()], ["ad.bin"])

    def test_not_found(self):
        r = self.run_cli(self.base + "status=404", self.base + "size=10")
        self.assertEqual(r.returncode, 1)
        self.assertIn("Dosya bulunamadı (404)", r.stderr)
        self.assertEqual(len(list(self.out.iterdir())), 1)

    def test_bad_usage(self):
        for args in (["--yok"], [], ["-n", "x", "http://a/"], ["-n", "0", "http://a/"], ["--limit", "5Q", "http://a/"],
                     ["-o", "a", "http://a/", "http://b/"], ["-d"]):
            r = self.run_cli(*args)
            self.assertEqual(r.returncode, 2, args)
            self.assertTrue(r.stderr)

    def test_limit(self):
        started = time.monotonic()
        r = self.run_cli("--limit", "1M", self.base + "size=2097152")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreater(time.monotonic() - started, 1.5)

    def test_interrupt_and_resume(self):
        p = subprocess.Popen([*self.args, "--limit", "1M", self.base + f"size={SIZE}&seed=5"],
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, creationflags=NEW_GROUP)
        time.sleep(1)
        p.send_signal(STOP)
        _, err = p.communicate(timeout=10)
        self.assertEqual(p.returncode, 130)
        self.assertIn("--resume", err)
        self.assertEqual([f.name for f in self.out.iterdir()], ["file.bin.kepce-part"])
        r = self.run_cli("--resume")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual((self.out / "file.bin").read_bytes(), body(SIZE, 5))
        r = self.run_cli("--resume")
        self.assertEqual(r.returncode, 0)
        self.assertIn("Yarım kalan indirme yok", r.stdout)

    def halfway(self, query):
        p = subprocess.Popen([*self.args, "--limit", "1M", self.base + query], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=NEW_GROUP)
        time.sleep(1)
        p.send_signal(STOP)
        self.assertEqual(p.wait(timeout=10), 130)

    def test_restart_after_remote_change(self):
        self.halfway(f"size={SIZE}&seed=5&etag=%22a%22")
        urllib.request.urlopen(self.base.replace("/file.bin?", "/set?etag=%22b%22&seed=7"), data=b"").close()
        r = self.run_cli("--resume")
        self.assertEqual(r.returncode, 1)
        self.assertIn("--restart", r.stderr)
        r = self.run_cli("--restart")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([f.name for f in self.out.iterdir()], ["file.bin"])
        self.assertEqual((self.out / "file.bin").read_bytes(), body(SIZE, 7))

    def test_clear(self):
        self.assertEqual(self.run_cli("-o", "tamam", self.base + "size=10").returncode, 0)
        self.halfway(f"size={SIZE}")
        r = self.run_cli("--clear")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([f.name for f in self.out.iterdir()], ["tamam"])
        self.assertIn("Yarım kalan indirme yok", self.run_cli("--resume").stdout)

    def test_default_database_path(self):
        env = os.environ | {("LOCALAPPDATA" if WINDOWS else "XDG_STATE_HOME"): str(Path(self.tmp.name, "state"))}
        r = subprocess.run([CLI, "-d", str(self.out), self.base + "size=10"], env=env, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(Path(self.tmp.name, "state/kepce/cli.db").exists())


unittest.main()
