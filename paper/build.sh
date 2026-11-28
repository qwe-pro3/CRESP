#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
python3 make_figures.py
pdflatex -interaction=nonstopmode main.tex
bibtex main
pdflatex -interaction=nonstopmode main.tex
pdflatex -interaction=nonstopmode main.tex
echo "==== pages / warnings ===="
python3 - << 'PY'
from pathlib import Path
log=Path("main.log").read_text(errors="replace")
for line in log.splitlines():
    if any(s in line for s in ("Output written", "Warning", "Error", "undefined", "Overfull", "Underfull", "Rerun")):
        if "font" in line.lower() and "Warning" in line:
            continue
        if "Citation" in line or "Reference" in line or "Overfull" in line or "Underfull" in line or "Output written" in line or "undefined" in line.lower() or line.startswith("!") or "Error" in line:
            print(line)
PY
pdfinfo main.pdf | egrep 'Pages|Page size|File size' || true
