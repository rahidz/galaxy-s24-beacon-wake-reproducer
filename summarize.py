"""Recompute the sleep and kernel tables with Python 3 (standard library)."""
import csv
from pathlib import Path

DATA = Path(__file__).parent / "data"
SECOND = 10**9
TRIM = 20 * SECOND


def rows(name):
    with (DATA / name).open(newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def show(run, phase, elapsed, wakes, asleep):
    rate = 60 * SECOND * wakes / elapsed
    print(f"{run:>3} {phase:10} {elapsed/SECOND:8.1f} {wakes:8} {rate:8.1f} {asleep/elapsed:7.1%}")


freezes = rows("freezes.tsv")
totals = {}
print("run phase       seconds  resumes  per_min  asleep")
for p in rows("phases.tsv"):
    run, phase = p["run"], p["phase"]
    lo, hi = int(p["start_ns"]) + TRIM, int(p["end_ns"]) - TRIM
    elapsed = hi - lo
    asleep = wakes = 0
    for span in freezes:
        if span["run"] == run:
            start, end = int(span["start_ns"]), int(span["end_ns"])
            asleep += max(0, min(hi, end) - max(lo, start))
            wakes += lo <= end < hi
    show(run, phase, elapsed, wakes, asleep)
    kind = phase.rstrip("123")
    t, n, s = totals.get(kind, (0, 0, 0))
    totals[kind] = t + elapsed, n + wakes, s + asleep

for kind, (t, n, s) in totals.items():
    show("all", kind, t, n, s)

# Separate windows: the kernel ring covers only the tail of run 2.
exits = rows("wifi-kernel-exits.tsv")
for kind, start, end in [("changing", "18:20:42", "18:21:29.85"), ("fixed", "18:21:32", "18:23:20")]:
    window = [r for r in exits if start <= r["exit_est"] < end]
    matches = sum(r["first_irq"] == "364" and r["firmware_reason"].startswith("BEACON_RECV (26)")
                  for r in window)
    print(f"{kind}: {matches}/{len(window)} resumes matched WLAN IRQ + BEACON_RECV")
