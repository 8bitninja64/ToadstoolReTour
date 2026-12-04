"""Summarizes MGTT_PERF pacing lines of a run log (build/runs/<name>/log.txt): in-match seconds, seconds with
a late frame (a gap over 20 ms), the longest gaps, and the main guest thread's CPU time per frame.

  python -I tools/dev/pacing_summary.py build/runs/<name>/log.txt [...]
"""
import re
import statistics
import sys

PAT = re.compile(r"\[\s*(\d+) info\] pacing: (\d+) frames/s, longest gap ([\d.]+) ms, (\d+) over 20 ms.*?"
                 r"game CPU ([\d.]+) ms/frame( \(match\))?")


def summarize(path):
    rows = []
    for line in open(path, encoding="utf-8", errors="replace"):
        m = PAT.search(line)
        if m and m.group(6):
            rows.append((int(m.group(1)), int(m.group(2)), float(m.group(3)), int(m.group(4)), float(m.group(5))))
    if not rows:
        print(f"{path}: no match pacing lines")
        return
    rows = rows[1:]  # the first match second includes the course load
    late = [r for r in rows if r[3] > 0]
    cpu = [r[4] for r in rows]
    gaps = sorted((r[2] for r in rows), reverse=True)[:5]
    throttled = sum(1 for r in rows if r[1] < 40)
    print(f"{path}: {len(rows)} match s, {len(late)} with a late frame ({sum(r[3] for r in late)} late frames), "
          f"longest gaps {', '.join(f'{g:.0f}' for g in gaps)} ms, game CPU {statistics.mean(cpu):.2f} ms/frame "
          f"(p95 {sorted(cpu)[int(len(cpu) * 0.95)]:.2f}){f', {throttled} throttled s' if throttled else ''}")


for p in sys.argv[1:]:
    summarize(p)
