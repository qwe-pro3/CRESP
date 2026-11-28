# CSCWD 2027 paper: CRESP

IEEE conference manuscript (authored, 6 pages including references) for CSCWD 2027.

## Title and authors

- Title: CRESP: Evaluating Experience Retention for Collaborative Multi-Robot Path Repair
- Authors: Feng Miao (D202287089@hust.edu.cn); Junwen Ding (junwending@hust.edu.cn); Zhipeng Lü (corresponding, zhipeng.lv@hust.edu.cn)
- Affiliation: School of Computer Science and Technology, Huazhong University of Science and Technology, Luoyu Road 1037, 430074, Wuhan, China

This paper empirically evaluates experience-retention and seed-selection policies for collaborative anytime multi-robot path repair. It is not a claim of a universally better MAPF solver. Local is an ablation, not a recommended default.

## Build

```bash
bash build.sh
```

Requires `pdflatex`, `bibtex`, `IEEEtran`, `tikz`, `algorithm`/`algpseudocode`, and Python 3 with matplotlib.

```bash
python3 make_figures.py
```

By default, `make_figures.py` rebuilds only the single-column relative \(D(60)\) chart. Fig. 2 is the frozen anytime-plus-inventory figure; pass `--rebuild-anytime` only if you intentionally want to regenerate it.

The official CSCWD 2027 site does not provide a conference-specific LaTeX class. The paper uses IEEEtran in `conference` mode (IEEE proceedings format required by the CFP).

## Reproducibility

This directory contains the paper sources, figure scripts, frozen and follow-up summary tables in `data/`, and the compiled `main.pdf`. Raw multi-GB solver traces are not included. Additional summary files live under `../experiments/reports/`.

- Public instances: MovingAI MAPF benchmark, https://movingai.com/benchmarks/mapf.html
- Source and supplementary results: https://github.com/qwe-pro3/CRESP

## Files

- `main.tex`, `references.bib`, `main.pdf`
- `figures/concept.tex` (TikZ concept sketch)
- `figures/d60-relative-to-reset.pdf`
- `figures/anytime-inventory.pdf` (frozen Fig. 2)
- `make_figures.py`, `build.sh`, `data/`
