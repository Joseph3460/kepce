#!/usr/bin/env python3
"""ThreadSanitizer raporlarını süzer. Kullanım: check_tsan.py RAPOR...

Qt Test'in "QtTest Watchdog" iş parçacığı Qt'nin içinde yanlış alarm üretir. TSan'ın kendi
susturma kuralları Qt Test üzerinden çağrılan bizim kodumuzu da gizleyeceği için burada ayıklanır.

Kuyruklu QMetaObject::invokeMethod da yanlış alarm üretir: veri kopyalanarak devredilir, ama kuyruğun
kilidi denetimsiz derlenmiş libQt6Core içindedir. Yalnızca, çakışan erişimlerden biri iletiyi
hazırlarken (invokeMethod içinde, kuyruğa konmadan önce) yapılmışsa rapor ayıklanır.
"""
import re
import sys
from pathlib import Path

def queued_call(report):
    accesses = report.split("\n\n")[:2]  # çakışan iki erişim; sonrası yalnızca bilgi
    return any(re.search(r"\binvokeMethod(CallableHelper|Impl)\b", a) for a in accesses)


def inside_qtdbus(report):
    """Qt'nin kendi D-Bus iş parçacığı. O tarafta bizim kodumuz görünüyorsa rapor ayıklanmaz."""
    names = dict(re.findall(r"Thread (T\d+) '([^']*)'", report))
    dbus = {t for t, name in names.items() if name == "QDBusConnection"}
    if not dbus:
        return False
    if "thread leak" in report or "lock-order-inversion" in report:
        return set(names) == dbus
    accesses = report.split("\n\n")[:2]
    return any(re.search(r"by thread (%s)\b" % "|".join(dbus), a) and "/kepce/" not in a for a in accesses)


bad = []
for name in sys.argv[1:]:
    for report in Path(name).read_text(errors="replace").split("=================="):
        if "WARNING: ThreadSanitizer" in report and "QtTest Watchdog" not in report and not queued_call(report) and not inside_qtdbus(report):
            bad.append(report)
print("\n".join(bad[:5]))
print(f"TSan: {len(bad)} gerçek uyarı")
sys.exit(bool(bad))
