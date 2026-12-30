#!/usr/bin/env python3
"""ThreadSanitizer raporlarını süzer. Kullanım: check_tsan.py RAPOR...

Qt Test'in "QtTest Watchdog" iş parçacığı Qt'nin içinde yanlış alarm üretir. TSan'ın kendi
susturma kuralları Qt Test üzerinden çağrılan bizim kodumuzu da gizleyeceği için burada ayıklanır.
"""
import sys
from pathlib import Path

bad = []
for name in sys.argv[1:]:
    for report in Path(name).read_text(errors="replace").split("=================="):
        if "WARNING: ThreadSanitizer" in report and "QtTest Watchdog" not in report:
            bad.append(report)
print("\n".join(bad[:5]))
print(f"TSan: {len(bad)} gerçek uyarı")
sys.exit(bool(bad))
