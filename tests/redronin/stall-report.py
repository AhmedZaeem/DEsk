#!/usr/bin/env python3
# rr/perf2: what tests/redronin/stall.sh measured, scene by scene: the worst
# wall-clock gap between the probe's frames, how many were over the limit,
# the pixels handed to the GPU per 2 s and what a frame cost the desk.
#   stall-report.py OUT_DIR MAX_MS BOOK_MB   (exit 1 if a scene is over)
import sys


def main():
    out, max_ms, book_mb = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    # STALL_LIMITS=scene:ms,...: a scene's own limit on its worst gap
    limits = {}
    for part in (sys.argv[4] if len(sys.argv) > 4 else "").split(","):
        if ":" in part:
            k, v = part.split(":", 1)
            limits[k.strip()] = float(v)
    off = float(open(out + "/clock").read())
    marks = {}
    for line in open(out + "/marks"):
        k, t = line.split()
        marks[k] = float(t)
    probe = []
    for line in open(out + "/probe.txt"):
        p = line.split()
        if len(p) == 2:
            probe.append((float(p[0]), float(p[1])))
    frames = []
    try:
        for line in open(out + "/frames.csv"):
            p = line.strip().split(",")
            if len(p) < 10:
                continue
            try:
                t = float(p[0]) + off
                frames.append((t, float(p[1]), float(p[4]), float(p[6]), float(p[7]),
                               float(p[8]), p[10] if len(p) > 10 else ""))
            except ValueError:
                continue
    except FileNotFoundError:
        pass
    bad = False
    lines = []
    for scene in ["stacks-open", "stacks", "focus", "book-open", "book", "settings", "conf"]:
        if scene not in marks or scene + "-end" not in marks:
            continue
        a, b = marks[scene], marks[scene + "-end"]
        gaps = [g for t, g in probe if a <= t <= b + 0.05]
        worst = max(gaps) if gaps else -1
        over = sum(1 for g in gaps if g > max_ms)
        fr = [f for f in frames if a <= f[0] <= b]
        kb = sum(f[5] for f in fr)
        span = max(b - a, 0.001)
        mb2 = kb / 1024.0 / span * 2.0
        cpu = [f[2] + f[3] for f in fr]
        between = [f[4] for f in fr]
        avg = sum(cpu) / len(cpu) if cpu else 0
        mx = max(cpu) if cpu else 0
        bmx = max(between) if between else 0
        dgap = max((f[1] for f in fr), default=0)
        lim = limits.get(scene, max_ms)
        ok = worst <= lim and (scene != "book" or mb2 <= book_mb)
        if scene in ("stacks-open", "book-open"):
            ok = True   # (opening: reported, not judged)
        bad = bad or not ok
        lines.append("%-12s %5.1fs  frames %4d  worst gap %7.1f ms  over %3.0f ms: %3d  "
                     "upload %7.1f MB/2s  cpu/frame %5.2f avg %6.1f max  between max %6.1f  "
                     "desk gap max %6.1f  %s" % (scene, span, len(gaps), worst, max_ms, over, mb2,
                                                 avg, mx, bmx, dgap, "ok" if ok else "OVER"))
        worst5 = sorted(((g, t) for t, g in probe if a <= t <= b + 0.05), reverse=True)[:5]
        lines.append("             worst at: " + ", ".join(
            "%.0f ms @%+.2fs" % (g, t - a) for g, t in worst5))
    rep = "\n".join(lines)
    print(rep)
    open(out + "/report.txt", "w").write(rep + "\n")
    sys.exit(1 if bad else 0)


main()
