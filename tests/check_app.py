"""
Runs the headless build for real (FreeRTOS tasks, LVGL, simulated sensor)
and checks the CSV it logs. Covers R6-R9 in docs/requirements.md.

usage: python3 check_app.py path/to/dashboard_headless
"""
import csv
import io
import subprocess
import sys
import tempfile
from pathlib import Path

failures = 0


def check(cond, msg):
    global failures
    print(("  ok    " if cond else "  FAIL  ") + msg)
    if not cond:
        failures += 1


def run(exe, *args, seconds):
    out = subprocess.run([exe, "--seconds", str(seconds), *args],
                         capture_output=True, text=True, timeout=seconds + 30)
    check(out.returncode == 0, f"exit code 0 (got {out.returncode})")
    return list(csv.DictReader(io.StringIO(out.stdout)))


def main(exe):
    print("normal room, 1 s interval, 8 s")
    rows = run(exe, "--interval", "1000", seconds=8)
    check(7 <= len(rows) <= 9, f"R6 about one sample per second ({len(rows)} rows)")
    check(all(r["ok"] == "1" for r in rows), "R6 every read ok")
    t = [float(r["temp_c"]) for r in rows]
    h = [float(r["hum_pct"]) for r in rows]
    p = [float(r["press_hpa"]) for r in rows]
    check(all(18 < x < 28 for x in t), f"R6 temperature plausible ({min(t):.1f}..{max(t):.1f} degC)")
    check(all(30 < x < 65 for x in h), f"R6 humidity plausible ({min(h):.1f}..{max(h):.1f} %)")
    check(all(1005 < x < 1020 for x in p), f"R6 pressure plausible ({min(p):.1f}..{max(p):.1f} hPa)")
    check(not any(r["temp_alarm"] == "1" for r in rows), "R8 no alarm in a normal room")

    gaps = [int(b["t_ms"]) - int(a["t_ms"]) for a, b in zip(rows, rows[1:])]
    check(all(990 <= g <= 1010 for g in gaps), f"R7 interval stays at 1000 ms (gaps {min(gaps)}..{max(gaps)} ms)")

    print("heater +12 degC, 0.5 s interval, 20 s")
    with tempfile.TemporaryDirectory() as d:
        rows = run(exe, "--interval", "500", "--heater", "12", "--shots", d, seconds=20)
        check(36 <= len(rows) <= 42, f"R7 two samples per second ({len(rows)} rows)")
        alarm = [r["temp_alarm"] == "1" for r in rows]
        check(not alarm[0], "R8 no alarm at the start")
        check(alarm[-1], "R8 alarm on once the room is above 30 degC")
        first = alarm.index(True) if True in alarm else None
        if first is not None:
            check(float(rows[first]["temp_c"]) > 30.0, "R8 alarm only above the limit")
            check(all(alarm[first:]), "R8 alarm stays on (no flicker)")
        check(float(rows[-1]["hum_pct"]) < float(rows[0]["hum_pct"]), "R6 humidity drops when the room heats up")
        for name in ("dashboard", "settings"):
            f = Path(d) / f"{name}.ppm"
            check(f.exists() and f.stat().st_size == 480 * 320 * 3 + 15, f"R9 screenshot {name}.ppm written")

    print(f"\n{failures} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
