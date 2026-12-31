#!/usr/bin/env python3
"""Oynatıcı taklidi: verilen adresi FAKE_ADDRESS dosyasına yazar."""
import os
import sys

target = os.environ["FAKE_ADDRESS"]
with open(target + ".tmp", "w") as f:
    f.write(sys.argv[1])
os.replace(target + ".tmp", target)
