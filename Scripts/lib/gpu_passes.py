"""Lists the most expensive GPU passes from a ProfileGPU table in a UE log."""
import re, sys
rows = []
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    if "LogRHI: Display:" not in line or "┃" not in line:
        continue
    cells = [c for c in line.split("LogRHI: Display:")[1].split("┃")]
    ms = re.search(r"([\d.]+) ms", cells[1]) if len(cells) > 3 else None
    total = re.search(r"([\d.]+) ms", cells[2]) if ms else None
    if ms and total:
        rows.append((float(ms[1]), float(total[1]), cells[1].split("│")[2].strip(), " ".join(cells[3].split())))
print("exclusive_ms inclusive_ms prims pass")
for r in sorted(rows, reverse=True)[:int(sys.argv[2]) if len(sys.argv) > 2 else 24]:
    print("%8.2f %8.2f %9s  %s" % r)
