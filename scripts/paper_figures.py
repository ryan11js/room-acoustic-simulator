"""Publication figures for the Acoustic Space paper (matplotlib).

    python scripts/paper_figures.py            # reuse build/paperdata if present, else simulate
    python scripts/paper_figures.py --regen    # re-run roomcli for every preset first
    python scripts/paper_figures.py --no-titles  # titles off (use the captions in the paper instead)

Data comes from the real simulator (roomcli render / materials / sbir at Normal quality) and from
output/analysis.csv (written by `ctest` / `roomcli demo`). Figures land in figures/paper/ as vector
PDF (for the paper) and 300 dpi PNG (for slides), with suggested captions in figures/paper/CAPTIONS.md.
"""
from __future__ import annotations

import argparse
import csv
import math
import re
import subprocess
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.patches import Patch, Polygon  # noqa: E402
from matplotlib.ticker import FixedLocator, NullLocator  # noqa: E402
from scipy.io import wavfile  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "build" / "paperdata"
OUT = ROOT / "figures" / "paper"
CLI = ROOT / "build" / "vs2022" / "tools" / "roomcli_artefacts" / "Release" / "roomcli.exe"
C = 343.0

PRESETS = ["Recording Studio", "Small Car", "Compact MPV (validation)", "Living Room", "Tiled Bathroom",
           "Lab Room (validation)", "Classroom (Ryder 237)", "Classroom (Ryder 237, 75% occupied)",
           "Foam-Treated Room (no bass traps)", "Bedroom (desk setup)"]
OCC = "Classroom (Ryder 237, 75% occupied)"
SHORT = {"Recording Studio": "Treated studio", "Small Car": "Small car", "Compact MPV (validation)": "Compact MPV",
         "Living Room": "Living room", "Tiled Bathroom": "Bathroom", "Lab Room (validation)": "Lab room (Autio)",
         "Classroom (Ryder 237)": "Classroom (empty)", "Classroom (Ryder 237, 75% occupied)": "Classroom (75% full)",
         "Foam-Treated Room (no bass traps)": "Foam-only studio",
         "Bedroom (desk setup)": "Bedroom"}
BANDS = [62.5, 125, 250, 500, 1000, 2000, 4000, 8000]
BAND_LABELS = ["63", "125", "250", "500", "1k", "2k", "4k", "8k"]

# ---- style (validated light palette; see the dataviz reference palette) -------------------------
SURFACE, INK, INK2, MUTED, GRID, AXIS = "#fcfcfb", "#0b0b0b", "#52514e", "#898781", "#e1e0d9", "#c3c2b7"
S1, S2, S3, S4 = "#2a78d6", "#eb6834", "#1baf7a", "#eda100"        # categorical slots 1-4, fixed order
SEQ5 = ["#86b6ef", "#5598e7", "#2a78d6", "#1c5cab", "#104281"]       # ordinal blue ramp (light -> dark)
BEFORE = "#b9b8b1"                                                   # de-emphasised "before" state
MARKERS = ["o", "s", "D", "^"]
LW = 1.6
WIDTH = 6.5          # in (full text width)
TITLES = True
MEASURED = ROOT / "measurement"

plt.rcParams.update({
    "font.family": "sans-serif",
    "font.sans-serif": ["Segoe UI", "Arial", "DejaVu Sans"],
    "font.size": 8.5,
    "axes.titlesize": 9,
    "axes.labelsize": 8.5,
    "axes.labelcolor": INK2,
    "axes.edgecolor": AXIS,
    "axes.linewidth": 0.6,
    "axes.facecolor": SURFACE,
    "axes.grid": True,
    "axes.axisbelow": True,
    "grid.color": GRID,
    "grid.linewidth": 0.5,
    "grid.linestyle": "-",
    "xtick.color": MUTED,
    "ytick.color": MUTED,
    "xtick.labelcolor": INK2,
    "ytick.labelcolor": INK2,
    "xtick.major.size": 0,
    "ytick.major.size": 0,
    "xtick.minor.size": 0,
    "ytick.minor.size": 0,
    "legend.frameon": False,
    "legend.fontsize": 8,
    "legend.labelcolor": INK2,
    "figure.facecolor": SURFACE,
    "savefig.facecolor": SURFACE,
    "lines.linewidth": LW,
    "lines.solid_capstyle": "round",
    "lines.solid_joinstyle": "round",
    "lines.markersize": 5,
    "lines.markeredgewidth": 1.0,
    "lines.markeredgecolor": SURFACE,   # surface ring around markers
    "pdf.fonttype": 42,
    "ps.fonttype": 42,
})


def style_axes(ax, grid_axis="y"):
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    ax.grid(False)
    if grid_axis:
        ax.grid(True, axis=grid_axis)
    ax.tick_params(pad=3)


def header(fig, title, subtitle=None):
    """Left-aligned title + subtitle in text inks (skipped with --no-titles)."""
    if not TITLES:
        return
    fig.text(0.01, 0.985, title, ha="left", va="top", fontsize=10, fontweight="semibold", color=INK)
    if subtitle:
        fig.text(0.01, 0.925, subtitle, ha="left", va="top", fontsize=8, color=INK2)


def new_fig(h, ncols=1, title=None, subtitle=None, **kw):
    fig, axes = plt.subplots(1, ncols, figsize=(WIDTH, h), **kw)
    top = 0.80 if (TITLES and subtitle) else (0.87 if TITLES and title else 0.97)
    fig.subplots_adjust(left=0.09, right=0.98, bottom=0.16, top=top, wspace=0.28)
    if title:
        header(fig, title, subtitle)
    return fig, axes


def band_axis(ax, lo=62.5, hi=8000):
    ax.set_xscale("log")
    ax.set_xlim(lo / 1.35, hi * 1.35)
    ticks = [b for b in BANDS if lo <= b <= hi]
    ax.xaxis.set_major_locator(FixedLocator(ticks))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.set_xticklabels([BAND_LABELS[BANDS.index(t)] for t in ticks])
    ax.set_xlabel("Octave band (Hz)")


def freq_axis(ax, lo, hi):
    ax.set_xscale("log")
    ax.set_xlim(lo, hi)
    cand = [20, 31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000]
    ticks = [t for t in cand if lo <= t <= hi]
    ax.xaxis.set_major_locator(FixedLocator(ticks))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.set_xticklabels([("%gk" % (t / 1000)) if t >= 1000 else ("%g" % t) for t in ticks])
    ax.set_xlabel("Frequency (Hz)")


def end_label(ax, x, y, text, dx=4, dy=0, ha="left", va="center", color=INK2):
    ax.annotate(text, (x, y), xytext=(dx, dy), textcoords="offset points", ha=ha, va=va, fontsize=7.8, color=color)


def rounded_bars(ax, specs, r_pt=1.8):
    """Bars with a rounded data end and a square baseline. specs: (x, height, width, colour, base).
    Call after the axis limits are final."""
    fig = ax.figure
    fig.canvas.draw()
    bb = ax.get_window_extent()
    (x0, x1), (y0, y1) = ax.get_xlim(), ax.get_ylim()
    r_px = r_pt * fig.dpi / 72.0
    rx = r_px / (bb.width / (x1 - x0))
    ry = r_px / (bb.height / (y1 - y0))
    for x, h, w, col, base in specs:
        if h == 0 or not np.isfinite(h):
            continue
        sg = 1.0 if h > 0 else -1.0
        top = base + h
        r_x, r_y = min(rx, w / 2), min(ry, abs(h))
        xl, xr = x - w / 2, x + w / 2
        pts = [(xl, base), (xl, top - sg * r_y)]
        for a in np.linspace(math.pi, math.pi / 2, 9):          # rounded corners at the data end only
            pts.append((xl + r_x + r_x * math.cos(a), top - sg * r_y + sg * r_y * math.sin(a)))
        for a in np.linspace(math.pi / 2, 0, 9):
            pts.append((xr - r_x + r_x * math.cos(a), top - sg * r_y + sg * r_y * math.sin(a)))
        pts.append((xr, base))
        ax.add_patch(Polygon(pts, closed=True, fc=col, ec="none", zorder=3))


def bar_legend(ax, items, **kw):
    ax.legend(handles=[Patch(fc=c, ec="none", label=l) for l, c in items], handlelength=0.9, handleheight=0.9, **kw)


def save(fig, name):
    OUT.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT / f"{name}.pdf")
    fig.savefig(OUT / f"{name}.png", dpi=300)
    plt.close(fig)
    print("  wrote", name)


# ---- data ---------------------------------------------------------------------------------------
def legal(name: str) -> str:
    return re.sub(r'[",;:/\\*?<>|]', "", name).strip()


def run(args):
    print("  $ roomcli", " ".join(args))
    subprocess.run([str(CLI), *args], check=True, stdout=subprocess.DEVNULL)


def regenerate(force: bool):
    if not CLI.exists():
        sys.exit(f"roomcli not found at {CLI} - build the project first (scripts\\build.ps1)")
    DATA.mkdir(parents=True, exist_ok=True)
    for p in PRESETS:
        if force or not (DATA / legal(p)).exists():
            run(["render", p, "--out", str(DATA), "--quality", "normal"])
    if force or not (DATA / (legal("Compact MPV (validation)") + "_s0.05")).exists():
        run(["render", "Compact MPV (validation)", "--out", str(DATA), "--quality", "normal", "--scattering", "0.05"])
    if force or not (DATA / "material_curves.csv").exists():
        run(["materials", "--out", str(DATA)])
    if force or not (DATA / "sbir_halfspace.csv").exists():
        run(["sbir", "--out", str(DATA)])


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    return rows[0], rows[1:]


def columns(path):
    head, rows = read_csv(path)
    out = {}
    for j, h in enumerate(head):
        vals = []
        for r in rows:
            v = r[j].rstrip("*") if j < len(r) else ""
            try:
                vals.append(float(v))
            except ValueError:
                vals.append(math.nan)
        out[h] = np.array(vals)
    return out


def metrics(preset, seat, suffix=""):
    return columns(DATA / (legal(preset) + suffix) / f"{legal(seat)}_metrics.csv")


def seat_files(preset, kind):
    return sorted((DATA / legal(preset)).glob(f"*_{kind}.csv"))


def first_seat(preset):
    order = {"Recording Studio": "Mix position", "Small Car": "Driver", "Compact MPV (validation)": "Driver (measured)",
             "Living Room": "Sofa centre", "Tiled Bathroom": "In the shower", "Lab Room (validation)": "Receiver 1",
             "Classroom (Ryder 237)": "Front row, centre", "Classroom (Ryder 237, 75% occupied)": "Front row, centre",
             "Foam-Treated Room (no bass traps)": "Mix position",
             "Bedroom (desk setup)": "Desk chair (mix position)"}
    return order[preset]


def analysis_rows():
    p = ROOT / "output" / "analysis.csv"
    if not p.exists():
        return []
    head, rows = read_csv(p)
    return [dict(zip(head, r)) for r in rows]


def analysis_bands(rows, preset, seat, quantity):
    for r in rows:
        if r["preset"] == preset and r["listener"] == seat and r["quantity"] == quantity:
            return np.array([float(r[k]) if r[k] else math.nan for k in BAND_LABELS]), float(r["STI"])
    return None, math.nan


CAPTIONS: list[tuple[str, str]] = []


def caption(name, text):
    CAPTIONS.append((name, text))


# ---- figures ------------------------------------------------------------------------------------
def fig_ir_anatomy():
    sr, x = wavfile.read(DATA / legal("Bedroom (desk setup)") / f"{legal('Desk chair (mix position)')}_omni.wav")
    h = x.astype(np.float64)
    if h.ndim > 1:
        h = h[:, 0]
    h /= np.max(np.abs(h))
    n0 = int(np.argmax(np.abs(h)))
    t = (np.arange(len(h)) - n0) / sr * 1000.0
    # 0.25 ms energy envelope (dB re direct sound peak)
    win = max(1, int(0.00025 * sr))
    env = np.convolve(h * h, np.ones(win) / win, mode="same")
    env_db = 10 * np.log10(np.maximum(env / env[n0], 1e-12))
    m = (t >= -2) & (t <= 120)

    fig, (a, b) = new_fig(2.7, 2, "Anatomy of a simulated impulse response",
                          "Bedroom, desk chair, omni receiver. Coherent image-source reflections, then the ray-traced noise tail",
                          gridspec_kw={"width_ratios": [1, 1.35]})
    tt = t[m]
    a.plot(tt[tt <= 25], h[m][tt <= 25], color=S1, lw=0.9)
    a.set_xlim(-1, 25)
    a.set_xlabel("Time after direct sound (ms)")
    a.set_ylabel("Pressure (normalised)")
    style_axes(a)
    a.set_ylim(-0.75, 1.12)
    a.annotate("direct sound", (0.05, 1.0), xytext=(8, -1), textcoords="offset points", fontsize=7.8, color=INK2, va="top")
    a.annotate("early reflections: image sources,\nsummed coherently (phase kept)", (6.0, 0.36), xytext=(9.0, 0.58),
               textcoords="data", fontsize=7.8, color=INK2, arrowprops=dict(arrowstyle="-", color=MUTED, lw=0.6))

    b.plot(tt, env_db[m], color=S1, lw=0.9)
    b.set_xlim(-2, 120)
    b.set_ylim(-60, 4)
    b.set_xlabel("Time after direct sound (ms)")
    b.set_ylabel("Energy envelope (dB re direct)")
    style_axes(b)
    b.annotate("discrete early reflections", (3.0, -12), xytext=(10, -50), textcoords="data", fontsize=7.6,
               color=INK2, arrowprops=dict(arrowstyle="-", color=MUTED, lw=0.6))
    b.text(118, -4, "late tail: octave-band Gaussian noise\nshaped to the ray-traced energy histogram",
           ha="right", va="top", fontsize=7.6, color=INK2)
    save(fig, "fig01_ir_anatomy")
    caption("fig01_ir_anatomy",
            "Simulated omnidirectional impulse response at the desk chair of the furnished bedroom. Left: the first 25 ms, "
            "where the direct sound and specular image-source reflections (desk, monitors, floor, ceiling, walls) are summed "
            "coherently. Right: 0.25 ms energy envelope; after the early part the response is a ray-traced, octave-band "
            "Gaussian-noise tail (Ewert et al., 2025).")


def fig_materials():
    cur = columns(DATA / "material_curves.csv")
    bands = {r[0]: r for r in read_csv(DATA / "materials_bands.csv")[1]}
    head = read_csv(DATA / "materials_bands.csv")[0]
    groups = [
        ("Gypsum plasters (Merli et al., 2023)", [("gypsum_plaster_ps100", "Plain (PS100)"), ("gypsum_plaster_sand", "+20 % sand"),
                                                  ("gypsum_plaster_cement", "+20 % cement"), ("gypsum_plaster_palm", "+20 % palm fibre")]),
        ("Wood-based panels (Smardzewski et al., 2015)", [("wood_tube_particleboard", "Tube particle board T17"),
                                                          ("wood_dendrolight", "DendroLight T14"),
                                                          ("wood_particleboard", "Particle board T10"),
                                                          ("wood_mdf_osb", "MDF / OSB / plywood")]),
    ]
    fig, axes = new_fig(3.5, 2, "Sound absorption of two families of building materials",
                        "Normal-incidence impedance-tube data, octave means. Dashed = extrapolated beyond the measured range",
                        sharey=True)
    fig.subplots_adjust(bottom=0.30, top=0.80)
    f = cur["freq_hz"]
    for ax, (title, mats) in zip(axes, groups):
        for k, (mid, label) in enumerate(mats):
            col = [S1, S2, S3, S4][k]
            y = cur[mid]
            inside = (f >= 125) & (f <= 4000)
            ax.plot(f[inside], y[inside], color=col)
            ax.plot(f[f <= 125], y[f <= 125], color=col, ls=(0, (2, 2)), lw=1.1)
            ax.plot(f[f >= 4000], y[f >= 4000], color=col, ls=(0, (2, 2)), lw=1.1)
            row = bands[mid]
            vals = [float(row[head.index("a" + b)].rstrip("*")) for b in ["125", "250", "500", "1k", "2k", "4k"]]
            ax.plot([125, 250, 500, 1000, 2000, 4000], vals, ls="none", marker=MARKERS[k], color=col, label=label)
        band_axis(ax)
        ax.set_ylim(0, 0.72)
        ax.set_title(title, loc="left", color=INK, fontsize=8.5)
        style_axes(ax)
        ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.24), ncol=2, handlelength=0.8, columnspacing=1.2, fontsize=7.6)
    axes[0].set_ylabel("Absorption coefficient α")
    save(fig, "fig02_materials")
    caption("fig02_materials",
            "Octave-band absorption coefficients used in the material library. Left: gypsum plasters with mineral and bio-based "
            "fillers (Merli et al., 2023): plain plaster reflects about 95 % of incident energy, while sand and cement fillers "
            "create a mid-frequency absorption peak. Right: wood-based panels (Smardzewski et al., 2015): only the porous, "
            "low-density tube particle board absorbs strongly. Markers are the tabulated values; dashed segments are "
            "extrapolated to the 63 Hz and 8 kHz bands used by the simulator.")


def fig_models():
    mod = columns(DATA / "model_curves.csv")
    bands = {r[0]: r for r in read_csv(DATA / "materials_bands.csv")[1]}
    head = read_csv(DATA / "materials_bands.csv")[0]
    f = mod["freq_hz"]
    fig, (a, b) = new_fig(3.0, 2, "Physical absorber models vs measurement",
                          "Solid = normal incidence, dashed = random incidence (Paris formula)", sharey=True)
    row = bands["wood_tube_particleboard"]
    meas = [float(row[head.index("a" + k)].rstrip("*")) for k in ["125", "250", "500", "1k", "2k", "4k"]]
    a.plot([125, 250, 500, 1000, 2000, 4000], meas, color=S2, marker="s", label="Measured (tube)")
    a.plot(f, mod["attenborough_T17_normal"], color=S1, label="Attenborough model")
    a.plot(f, mod["attenborough_T17_random"], color=S1, ls=(0, (3, 2)), lw=1.2)
    a.set_title("Tube particle board T17 (220 kg/m³, 28 mm)", loc="left", color=INK, fontsize=8.5)
    a.legend(loc="upper left", handlelength=1.6)
    for k, (key, label) in enumerate([("delany_bazley_50mm", "50 mm"), ("delany_bazley_100mm", "100 mm")]):
        col = [S1, S3][k]
        b.plot(f, mod[key + "_normal"], color=col, label=f"Mineral wool {label}")
        b.plot(f, mod[key + "_random"], color=col, ls=(0, (3, 2)), lw=1.2)
    b.set_title("Delany–Bazley fibrous layer, σ = 10 kN·s/m⁴", loc="left", color=INK, fontsize=8.5)
    b.legend(loc="lower right", handlelength=1.6)
    for ax in (a, b):
        freq_axis(ax, 63, 8000)
        ax.set_ylim(0, 1.05)
        style_axes(ax)
    a.set_ylabel("Absorption coefficient α")
    save(fig, "fig03_absorber_models")
    caption("fig03_absorber_models",
            "Left: an Attenborough-type rigid-frame porous model driven only by board density (Smardzewski et al., 2015, "
            "Eqs. 4–13) gets the trend of the T17 particle board wrong: it under-predicts below 1 kHz and over-predicts above, "
            "reproducing the authors' conclusion that wood panels are not rigid-frame absorbers. Right: the Delany–Bazley model "
            "for genuinely fibrous layers behaves as expected; thicker layers absorb lower frequencies, and random-incidence "
            "values (Paris formula) differ from normal incidence.")


def fig_sabine_eyring():
    rows = []
    for p in PRESETS:
        m = metrics(p, first_seat(p))
        i = BANDS.index(1000)
        rows.append((SHORT[p], m["T20_s"][i], m["Sabine_s"][i], m["Eyring_s"][i]))
    rows.sort(key=lambda r: r[1])
    fig, ax = new_fig(3.2, 1, "Reverberation time: simulation vs the classical formulas",
                      "T20 at 1 kHz from the simulated impulse response vs Sabine and Eyring predictions for the same room")
    fig.subplots_adjust(left=0.20)
    y = np.arange(len(rows))
    for k, r in enumerate(rows):
        lo, hi = min(r[1:]), max(r[1:])
        ax.plot([lo, hi], [k, k], color=GRID, lw=2.2, solid_capstyle="round", zorder=1)
    # each estimate on its own sub-row so coinciding values (lab room) stay visible
    ax.plot([r[2] for r in rows], y + 0.2, ls="none", marker="s", ms=5.5, color=S2, label="Sabine", zorder=3)
    ax.plot([r[1] for r in rows], y, ls="none", marker="o", ms=6.5, color=S1, label="Simulated T20", zorder=4)
    ax.plot([r[3] for r in rows], y - 0.2, ls="none", marker="D", ms=5, color=S3, label="Eyring", zorder=3)
    ax.set_yticks(y)
    ax.set_yticklabels([r[0] for r in rows])
    ax.set_xscale("log")
    ticks = [0.05, 0.1, 0.2, 0.5, 1, 2, 3]
    ax.xaxis.set_major_locator(FixedLocator(ticks))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.set_xticklabels([f"{t:g}" for t in ticks])
    ax.set_xlim(0.04, 3.5)
    ax.set_xlabel("Reverberation time at 1 kHz (s, log scale)")
    style_axes(ax, "x")
    ax.legend(loc="lower right", ncol=3, handletextpad=0.3, columnspacing=1.2)
    save(fig, "fig04_sabine_eyring")
    caption("fig04_sabine_eyring",
            "Reverberation time at 1 kHz for every modelled room. In the uniformly hard lab room (Autio et al., 2021 "
            "materials) the simulation, Sabine and Eyring agree. Sabine overestimates the heavily damped studios, where Eyring "
            "is closer. Rooms whose absorption is concentrated on a few surfaces (rug and sofa, bedding, a drop ceiling, towels, "
            "car seats) decay more slowly than both formulas predict: the formulas assume a diffuse field, while sound "
            "travelling between the remaining hard, parallel surfaces keeps meeting little absorption.")


def fig_studio_foam(arows):
    fig, (a, b) = new_fig(3.0, 2, "Bass traps vs foam: same room, same speakers",
                          "Mix position. Foam treats mids and highs only; porous absorbers on air gaps and corner traps reach the bass")
    rooms = [("Recording Studio", "Treated (bass traps)", S1, "o"), ("Foam-Treated Room (no bass traps)", "Foam only", S2, "s")]
    for p, lab, col, mk in rooms:
        m = metrics(p, "Mix position")
        t20 = np.where(m["T20_s"] < 0.015, np.nan, m["T20_s"])   # decay too fast to fit (direct sound dominates)
        a.plot(BANDS, t20, color=col, marker=mk, label=lab)
    band_axis(a)
    a.set_ylim(0, None)
    a.set_ylabel("T20 (s)")
    a.set_title("Reverberation time", loc="left", color=INK, fontsize=8.5)
    a.legend(loc="upper right")
    style_axes(a)

    width = 0.36
    specs = []
    xs = np.arange(len(BANDS))
    have = False
    for k, (p, lab, col, _) in enumerate(rooms):
        tc, _ = analysis_bands(arows, p, "Mix position", "tonal_change_db")
        if tc is None:
            continue
        have = True
        for i, v in enumerate(tc):
            specs.append((xs[i] + (k - 0.5) * (width + 0.04), v, width, col, 0.0))
    b.set_xlim(-0.6, len(BANDS) - 0.4)
    b.set_ylim(-4, 10)
    b.axhline(0, color=AXIS, lw=0.8, zorder=2)
    b.set_xticks(xs)
    b.set_xticklabels(BAND_LABELS)
    b.set_xlabel("Octave band (Hz)")
    b.set_ylabel("Level change vs dry music (dB)")
    b.set_title("Tonal change of the music", loc="left", color=INK, fontsize=8.5)
    style_axes(b)
    if have:
        rounded_bars(b, specs)
        bar_legend(b, [("Treated", S1), ("Foam only", S2)], loc="upper right")
    else:
        b.text(0.5, 0.5, "run ctest (music demos) for this panel", transform=b.transAxes, ha="center", color=MUTED)
    save(fig, "fig05_bass_traps_vs_foam")
    caption("fig05_bass_traps_vs_foam",
            "Recording studio with broadband panels on air gaps, a deep back-wall absorber and corner bass traps "
            "(Delany–Bazley materials) vs the same room treated with thin foam only. Left: foam leaves the 63–125 Hz decay "
            "almost an order of magnitude longer than the mid-frequency decay. Right: measured on music, the foam-only room "
            "adds about 8 dB of bass at the mix position; the treated room stays within about ±2 dB. (Foam-only 8 kHz T20 "
            "omitted: the decay is too fast to fit once the direct sound dominates.)")


def fig_car():
    mp = "Compact MPV (validation)"
    m = metrics(mp, "Driver (measured)")
    ms = metrics(mp, "Driver (measured)", "_s0.05")
    ref = m["ref_T20_s"]
    ok = np.isfinite(ref)
    f = np.array(BANDS)[ok]
    fig, (a, b) = new_fig(3.0, 2, "Car cabin validation against measured data",
                          "Driver seat of a compact MPV. Measured T20: D'Andrea Fonseca et al. (2021). 1 JND = 5 % of T (ISO 3382-1)")
    a.fill_between(f, ref[ok] * 0.95, ref[ok] * 1.05, color=MUTED, alpha=0.18, lw=0)
    a.plot(f, ref[ok], color=INK2, marker="o", ms=4.5, lw=1.2, label="Measured (±1 JND shaded)")
    a.plot(f, m["T20_s"][ok], color=S1, marker="s", label="Simulated, clutter scattering")
    a.plot(f, ms["T20_s"][ok], color=S2, marker="D", label="Simulated, smooth surfaces (s = 0.05)")
    band_axis(a, f.min(), f.max())
    a.set_ylim(0, None)
    a.set_ylabel("T20 (s)")
    a.set_title("Reverberation time", loc="left", color=INK, fontsize=8.5)
    a.set_ylim(0, 0.21)
    a.legend(loc="lower left", fontsize=7.2)
    style_axes(a)

    xs = np.arange(len(f))
    e1 = (m["T20_s"][ok] - ref[ok]) / (0.05 * ref[ok])
    e2 = (ms["T20_s"][ok] - ref[ok]) / (0.05 * ref[ok])
    b.axhspan(-1, 1, color=MUTED, alpha=0.15, lw=0)
    b.axhline(0, color=AXIS, lw=0.8, zorder=2)
    b.set_xlim(-0.6, len(f) - 0.4)
    allv = np.concatenate([e1, e2])
    b.set_ylim(min(-3, math.floor(np.nanmin(allv)) - 1), math.ceil(np.nanmax(allv)) + 3)
    b.set_xticks(xs)
    b.set_xticklabels([BAND_LABELS[BANDS.index(v)] for v in f])
    b.set_xlabel("Octave band (Hz)")
    b.set_ylabel("T20 error (JND)")
    b.set_title("Error vs measurement", loc="left", color=INK, fontsize=8.5)
    style_axes(b)
    w = 0.36
    rounded_bars(b, [(x - 0.2, v, w, S1, 0.0) for x, v in zip(xs, e1)] + [(x + 0.2, v, w, S2, 0.0) for x, v in zip(xs, e2)])
    b.text(-0.55, -1.4, "±1 JND", ha="left", va="top", fontsize=7.2, color=INK2)
    bar_legend(b, [("Clutter scattering", S1), ("Smooth surfaces", S2)], loc="upper left", fontsize=7.2)
    save(fig, "fig06_car_validation")
    caption("fig06_car_validation",
            "Validation against the measured binaural car-cabin data of D'Andrea Fonseca et al. (2021). With the four door "
            "speakers placed from the paper's Table II, a flat-faced cabin with smooth-surface scattering (s = 0.05) over-predicts "
            "T20 at most bands, because sound flutters between parallel hard panels. Using a furniture-like scattering profile for "
            "the trim (standing in for curvature, handles and gaps; cf. Autio et al., 2021) brings the simulation within a few "
            "JND. Below the Schroeder frequency (≈ 350 Hz) geometrical acoustics is approximate.")


def fig_sbir():
    d = columns(DATA / "sbir_halfspace.csv")
    f = d["freq_hz"]
    dists = [0.15, 0.30, 0.60, 1.00, 1.50]
    fig, ax = new_fig(3.1, 1, "Speaker near a wall: interference between direct and reflected sound",
                      "Omni source at distance d from one rigid wall, listener 3 m away. Ticks mark the predicted first notch c/(4d)")
    for k, dd in enumerate(dists):
        y = d[f"halfspace_d_{dd:.2f}m"] + 20 * math.log10(3.0)   # re direct sound alone
        col = SEQ5[k]
        ax.plot(f, y, color=col, lw=1.4, label=f"d = {dd:.2f} m")
        fn = C / (4 * dd)
        yn = np.interp(fn, f, y)
        ax.plot([fn], [max(yn, -24)], marker="v", ms=5.5, color=col, ls="none", zorder=4)
    ax.axhline(0, color=AXIS, lw=0.8)
    freq_axis(ax, 20, 2000)
    ax.set_ylim(-25, 9)
    ax.set_ylabel("Level re direct sound alone (dB)")
    ax.text(21, 6.6, "low frequencies: reflection in phase, up to +6 dB", fontsize=7.6, color=INK2)
    style_axes(ax)
    ax.legend(loc="lower left", ncol=5, handlelength=1.2, columnspacing=1.0, fontsize=7.4)
    save(fig, "fig07_speaker_boundary_interference")
    caption("fig07_speaker_boundary_interference",
            "Speaker-boundary interference computed with the coherent image-source method. The wall reflection travels 2d "
            "further than the direct sound: below c/(4d) it adds in phase (boundary gain approaching +6 dB), at c/(4d) it "
            "arrives half a wavelength late and cancels, producing a comb filter. The simulated notches match c/(4d) within "
            "1–2 Hz for every distance. A sine tone samples one point of this curve; broadband music hears the whole comb.")


def fig_edc():
    rooms = [("Recording Studio", "Treated studio", S1), ("Bedroom (desk setup)", "Bedroom", S2),
             ("Classroom (Ryder 237)", "Classroom", S3), ("Lab Room (validation)", "Lab room", S4)]
    fig, ax = new_fig(3.0, 1, "Energy decay curves",
                      "Schroeder backward-integrated decay of the simulated omni impulse response (first seat of each room)")
    for p, lab, col in rooms:
        e = columns(DATA / legal(p) / f"{legal(first_seat(p))}_edc.csv")
        t, y = e["time_s"], e["edc_db"]
        # stop at -45 dB: below that the backward integration runs into the end of the finite IR
        stop = int(np.argmax(y <= -45)) if np.any(y <= -45) else len(y)
        keep = t[:stop] <= 1.3
        tt, yy = t[:stop][keep], y[:stop][keep]
        ax.plot(tt, yy, color=col, lw=1.6)
        if tt[-1] > 1.2:   # runs off the right edge: label above the end
            end_label(ax, tt[-1], yy[-1], lab, dx=-2, dy=7, ha="right", va="bottom")
        else:
            end_label(ax, tt[-1], yy[-1], lab, dx=5, dy=0)
    ax.set_xlim(0, 1.3)
    ax.set_ylim(-47, 2)
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Energy decay (dB)")
    style_axes(ax)
    for lab, col in [(r[1], r[2]) for r in rooms]:
        ax.plot([], [], color=col, label=lab)
    ax.legend(loc="upper right", ncol=4, handlelength=1.2, fontsize=7.4)
    save(fig, "fig08_energy_decay")
    caption("fig08_energy_decay",
            "Schroeder energy decay curves (ISO 3382-1) of four simulated rooms. The slope gives the reverberation time: "
            "about 0.07 s in the treated studio, 0.4 s in the furnished bedroom, about 0.8 s in the classroom and 2.5 s in "
            "the hard-walled lab room. The small step in the lab-room curve near 0.28 s is the hand-off from the shoebox "
            "image-source lattice to the ray-traced tail. Curves are shown down to −45 dB, above the truncation of the "
            "finite impulse responses.")


def fig_echo_density():
    rooms = [("Bedroom (desk setup)", "Bedroom", S1), ("Classroom (Ryder 237)", "Classroom", S2),
             ("Living Room", "Living room", S3)]
    fig, ax = new_fig(2.8, 1, "Echo density: from discrete reflections to a diffuse tail",
                      "Normalised echo density (Abel & Huang, 25 ms window) of the simulated omni impulse responses")
    for p, lab, col in rooms:
        e = columns(DATA / legal(p) / f"{legal(first_seat(p))}_echo_density.csv")
        t, y = e["time_s"] * 1000, e["normalised_echo_density"]
        k = max(1, int(len(y) / 400))
        ys = np.convolve(y, np.ones(5) / 5, mode="same")
        ax.plot(t[::k], ys[::k], color=col, lw=1.5, label=lab)
    ax.axhline(1.0, color=AXIS, lw=0.8)
    ax.text(2, 1.03, "Gaussian noise = 1", ha="left", va="bottom", fontsize=7.4, color=INK2)
    ax.set_xlim(0, 300)
    ax.set_ylim(0, 1.15)
    ax.set_xlabel("Time (ms)")
    ax.set_ylabel("Normalised echo density")
    style_axes(ax)
    ax.legend(loc="lower right", ncol=3)
    save(fig, "fig09_echo_density")
    caption("fig09_echo_density",
            "Normalised echo density of simulated impulse responses. Early on the response is a sparse sequence of discrete "
            "image-source reflections (density below 1); within tens of milliseconds it reaches the value of Gaussian noise. "
            "Ewert et al. (2025) found that a Gaussian-noise carrier reproduces measured echo density, whereas a time-varying "
            "Poisson impulse train sounds too sparse.")


def finite_reflector(f, Lu, Lv, d1, d2):
    a = 2 * d1 * d2 / (d1 + d2)
    g = lambda L: np.minimum(1.0, f / (C * a / (2 * L * L)))
    return g(Lu) * g(Lv)


def fig_finite_reflector():
    f = np.geomspace(31.5, 16000, 400)
    # desk: speaker 0.15 m and ear 0.41 m above the desk top, 1.0 m apart horizontally (grazing, theta ~ 60 deg)
    hs, hr, dx = 0.15, 0.41, 1.0
    xr = dx * hs / (hs + hr)
    d1, d2 = math.hypot(xr, hs), math.hypot(dx - xr, hr)
    cos_t = hs / d1
    cases = [("Wall-sized panel 2 × 2 m, 2 m away", finite_reflector(f, 2.0, 2.0, 2.0, 2.0), S1),
             ("Desk top 1.6 × 0.76 m, speaker on the desk", finite_reflector(f, 1.6, 0.76 * cos_t, d1, d2), S2),
             ("Monitor 0.53 × 0.32 m, 0.3 m from the speaker", finite_reflector(f, 0.53 * 0.7, 0.32, 0.3, 0.8), S3)]
    fig, ax = new_fig(2.9, 1, "Why small objects reflect less bass",
                      "Specular reflection loss of a finite reflector (Rindel, 1986): −3 dB/octave per dimension below f_g = c·a*/(2L²)")
    for lab, e, col in cases:
        ydb = 10 * np.log10(e)
        ax.plot(f, ydb, color=col, label=lab)
    ax.axhline(0, color=AXIS, lw=0.8)
    freq_axis(ax, 31.5, 16000)
    ax.set_ylim(-22, 2)
    ax.set_ylabel("Reflected energy re infinite plane (dB)")
    style_axes(ax)
    ax.legend(loc="lower right")
    save(fig, "fig10_finite_reflectors")
    caption("fig10_finite_reflectors",
            "Diffraction loss of finite free-standing reflectors applied to image-source reflections (Rindel, 1986). Below "
            "the limit frequency f_g = c·a*/(2L²), with a* = 2d₁d₂/(d₁+d₂), a reflector smaller than the first Fresnel zone "
            "reflects 3 dB less per octave per dimension. A wall-sized panel reflects fully above about 100 Hz; the desk under "
            f"desktop speakers (grazing incidence, cos θ = {cos_t:.2f}) only above about 0.5 kHz; a monitor only above about "
            "0.7 kHz. Without this correction a geometric model would predict spurious low-frequency comb filtering from "
            "furniture.")


def fig_tail_bug():
    # tonal change re dry music, before/after the late-tail calibration fix (docs/PAPER_NOTES.md, section 7)
    rooms = ["Foam\nstudio", "Lab room\n(omni)", "MPV\n(driver)"]
    data = {"63 Hz": ([18.0, 6.3, 10.8], [8.3, 7.0, 0.8]), "125 Hz": ([22.7, 6.1, 17.7], [7.7, 1.9, 9.8]),
            "8 kHz": ([-7.7, -16.0, -28.4], [-2.0, -3.7, -3.5])}
    fig, axes = new_fig(2.9, 3, "A calibration bug found by listening",
                        "Tonal change of music vs the dry signal before and after fixing the late-tail band levels", sharey=True)
    fig.subplots_adjust(wspace=0.12, bottom=0.2)
    xs = np.arange(3)
    for ax, (band, (bef, aft)) in zip(axes, data.items()):
        ax.set_xlim(-0.6, 2.6)
        ax.set_ylim(-31, 25)
        ax.axhline(0, color=AXIS, lw=0.8, zorder=2)
        ax.set_xticks(xs)
        ax.set_xticklabels(rooms, fontsize=7.2)
        ax.set_title(band, loc="left", color=INK, fontsize=8.5)
        style_axes(ax)
        rounded_bars(ax, [(x - 0.2, v, 0.36, BEFORE, 0.0) for x, v in zip(xs, bef)] +
                     [(x + 0.2, v, 0.36, S1, 0.0) for x, v in zip(xs, aft)])
    axes[0].set_ylabel("Level change vs dry (dB)")
    bar_legend(axes[2], [("Before fix", BEFORE), ("After fix", S1)], loc="upper right", fontsize=7.4)
    save(fig, "fig11_tail_calibration_fix")
    caption("fig11_tail_calibration_fix",
            "Effect of a level-calibration error in the late reverberation that decay-time tests could not detect. The ray-traced "
            "energy of each octave band was matched to noise without the band's share of a white impulse, making every tail "
            "about 9 dB too bassy and 14 dB too dark in the top band. It was found by comparing spectrograms and band levels of "
            "auralised music with the dry signal. The remaining MPV 125 Hz boost is the cabin's real low-frequency build-up; "
            "the 8 kHz value after the fix includes the coaxial door-speaker model.")


def seat_t20(preset):
    ms = [columns(p) for p in seat_files(preset, "metrics")]
    t = np.array([m["T20_s"] for m in ms])
    return t, ms[0]


def fig_bedroom():
    t, m0 = seat_t20("Bedroom (desk setup)")
    fig, ax = new_fig(2.9, 1, "Furnished bedroom: absorption placement beats the formulas",
                      "T20 per octave band: ray-traced (mean of 5 seats, range shaded) vs Sabine and Eyring for the same surfaces")
    ax.fill_between(BANDS, t.min(0), t.max(0), color=S1, alpha=0.12, lw=0)
    ax.plot(BANDS, t.mean(0), color=S1, marker="o", label="Simulated (5 seats)")
    ax.plot(BANDS, m0["Sabine_s"], color=S2, marker="s", label="Sabine")
    ax.plot(BANDS, m0["Eyring_s"], color=S3, marker="D", label="Eyring")
    band_axis(ax)
    ax.set_ylim(0, 0.65)
    ax.set_ylabel("T20 (s)")
    style_axes(ax)
    ax.legend(loc="upper right", ncol=3)
    save(fig, "fig12_bedroom_nondiffuse")
    mid = slice(3, 6)   # 500 Hz - 2 kHz
    ratio = float(np.mean(t.mean(0)[mid]) / np.mean(m0["Eyring_s"][mid]))
    caption("fig12_bedroom_nondiffuse",
            "Reverberation in the furnished basement bedroom (38.6 m³, 2.03 m ceiling). Most absorption (bed, bedding, bags of "
            "linens, clothes, rug) sits low or on side walls, while the hard laminate floor and drywall ceiling face each other "
            f"2 m apart and sustain a vertical flutter. The ray-traced decay is therefore about {100 * (ratio - 1):.0f} % longer "
            "than Eyring's diffuse-field prediction at 500 Hz–2 kHz. Whether the real room behaves like this is exactly what "
            "an in-room sweep measurement (roomcli sweep / measure) can settle.")


def fig_classroom(arows):
    te, _ = seat_t20("Classroom (Ryder 237)")
    to, _ = seat_t20(OCC)
    fig, ax = new_fig(2.9, 1, "Classroom acoustics vs the ANSI/ASA S12.60 target",
                      "Ryder 237 (30 × 20 ft, 9 ft drop ceiling). T20 per band, mean of 5 seats with range shaded")
    for t, col, mk, lab in ((te, S1, "o", "Empty"), (to, S2, "s", "75 % occupied (27 of 36 seats)")):
        ax.fill_between(BANDS, t.min(0), t.max(0), color=col, alpha=0.12, lw=0)
        ax.plot(BANDS, t.mean(0), color=col, marker=mk, label=lab)
    ax.plot([500, 2000], [0.6, 0.6], color=INK2, lw=2.0, solid_capstyle="butt")
    ax.annotate("ANSI/ASA S12.60: 0.6 s, unoccupied (500 Hz–2 kHz)", (500, 0.6), xytext=(0, -5), textcoords="offset points",
                ha="left", va="top", fontsize=7.6, color=INK2)
    def sti(preset):
        v = [float(r["STI"]) for r in arows if r.get("preset") == preset and r["quantity"] == "tonal_change_db"]
        return f"{min(v):.2f}–{max(v):.2f}" if v else "n/a"
    ax.text(0.99, 0.04, f"STI empty {sti('Classroom (Ryder 237)')}, occupied {sti(OCC)} (noise-free)",
            transform=ax.transAxes, ha="right", va="bottom", fontsize=7.6, color=INK2)
    band_axis(ax)
    ax.set_ylim(0, None)
    ax.set_ylabel("T20 (s)")
    style_axes(ax)
    ax.legend(loc="upper right", ncol=2)
    save(fig, "fig13_classroom")
    mid = slice(3, 6)
    e, o = float(np.mean(te.mean(0)[mid])), float(np.mean(to.mean(0)[mid]))
    caption("fig13_classroom",
            "Simulated reverberation time of the Ryder 237 classroom model, built from measured dimensions (30 × 20 ft, 108 in "
            "mineral-fibre drop ceiling, window reveal, board, 12 tables, 36 chairs, piano). Empty, the 500 Hz–2 kHz mean T20 is "
            f"{e:.2f} s, above the 0.6 s limit of ANSI/ASA S12.60 for unoccupied core learning spaces under 283 m³: the "
            "absorption is concentrated on the ceiling, so sound flutters between the hard walls (the classic non-diffuse "
            f"classroom). With 75 % of the seats taken (box-model students, ~0.45 m² Sabine each at 1 kHz) it drops to {o:.2f} s. "
            "STI from the simulated impulse responses, without background noise.")


def fig_lowcut_bug():
    # the bug: the speaker's LR4 high-pass ran on a direct-sound buffer that ended 18 samples after the arrival
    from scipy import signal
    fs = 48000
    b, a = signal.butter(2, 80, "high", fs=fs)
    x = np.zeros(fs); x[16] = 1
    y = signal.lfilter(b, a, signal.lfilter(b, a, x))
    sos_b4 = signal.butter(4, 80, "high", fs=fs, output="sos")
    yb4 = signal.sosfilt(sos_b4, x)
    f = np.geomspace(20, 4000, 400)
    def mag(h):
        _, H = signal.freqz(h, worN=f, fs=fs)
        return 20 * np.log10(np.maximum(np.abs(H), 1e-9))
    fig, ax = new_fig(2.9, 1, "A truncated filter tail that only showed up in the bass",
                      "Low-cut of the direct sound: speaker model (LR4 at 80 Hz) vs what the old renderer produced")
    ax.plot(f, mag(y), color=S1, label="LR4 high-pass, full response (fixed)")
    ax.plot(f, mag(y[:16 + 18]), color=S2, marker=None, label="Same filter cut 18 samples after the arrival (old)")
    ax.plot(f, mag(yb4), color=S3, ls="--", lw=1.3, label="Vented-box roll-off, B4 (new option, CR3)")
    freq_axis(ax, 20, 4000)
    ax.set_ylim(-36, 4)
    ax.set_ylabel("Level (dB)")
    style_axes(ax)
    ax.legend(loc="lower right")
    save(fig, "fig15_direct_lowcut_bug")
    caption("fig15_direct_lowcut_bug",
            "The speaker's high-pass (here the CR3's 80 Hz roll-off) was applied to the direct-sound buffer, which ends a few "
            "samples after the arrival. Cutting the recursive filter's ringing there turns the 24 dB/oct roll-off into a −5 dB "
            "shelf reaching up to ~500 Hz, with the wrong phase relative to the early reflections. Found while investigating a "
            "listening comparison of the real bedroom with its model (\"the emulation lacks the boom\"); fixed by letting every "
            "filtered buffer ring out. The dashed curve is the vented-box (4th-order Butterworth) alignment now used for "
            "speakers whose rated low limit is a −3 dB point.")


def fig_measured():
    d = MEASURED
    if not (d / "metrics.csv").exists():
        print(f"  (no in-room measurement in {d}; run roomcli sweep / measure to add fig14)")
        return
    info = dict(l.split("=", 1) for l in (d / "info.txt").read_text(encoding="utf-8").splitlines() if "=" in l)
    head, raw = read_csv(d / "metrics.csv")
    rows = [dict(zip(head, r)) for r in raw]
    def series(ir, q, col):
        out = []
        for b in BANDS:
            v = [r[col] for r in rows if r["ir"] == ir and r["quantity"] == q and abs(float(r["band_hz"]) - b) < 1]
            out.append(float(v[0]) if v and v[0] else math.nan)
        return np.array(out)
    env = columns(d / "early_envelope.csv")
    fig, axes = new_fig(3.0, 2, "In-room measurement vs simulation",
                        f"{info.get('room', '')}, seat '{info.get('seat', '')}', sine-sweep measurement (both speakers)")
    fig.subplots_adjust(wspace=0.28)
    ax = axes[0]
    mt, st = series("L+R", "T20", "measured"), series("L+R", "T20", "simulated")
    ax.fill_between(BANDS, mt * 0.95, mt * 1.05, color=S1, alpha=0.12, lw=0)
    ax.plot(BANDS, mt, color=S1, marker="o", label="Measured (±1 JND)")
    ax.plot(BANDS, st, color=S2, marker="s", label="Simulated")
    band_axis(ax)
    ax.set_ylim(0, None)
    ax.set_ylabel("T20 (s)")
    ax.set_title("Reverberation time", loc="left", fontsize=8.5)
    style_axes(ax)
    ax.legend(loc="upper right")
    ax = axes[1]
    ax.plot(env["time_ms"], env["measured_LR_db"], color=S1, lw=1.0, label="Measured")
    ax.plot(env["time_ms"], env["simulated_LR_db"], color=S2, lw=1.0, label="Simulated")
    ax.set_xlim(-1, 30)
    ax.set_ylim(-40, 2)
    ax.set_xlabel("Time after the direct sound (ms)")
    ax.set_ylabel("Envelope (dB re peak)")
    ax.set_title("First 30 ms (reflection arrivals)", loc="left", fontsize=8.5)
    style_axes(ax, grid_axis="both")
    ax.legend(loc="upper right")
    save(fig, "fig14_measured_vs_simulated")
    caption("fig14_measured_vs_simulated",
            f"Validation in the real room: exponential sine sweeps (Farina 2000) through each speaker, recorded at the "
            f"listening position ('{info.get('seat', '')}') and deconvolved, against the simulated omni impulse response of the "
            "same seat. Left: T20 with noise compensation (Lundeby-style truncation); shading is ±1 JND (5 %). Right: early "
            "envelope, where individual reflections (desk, walls, ceiling) can be matched by arrival time. The right speaker "
            f"arrives {float(info.get('right_minus_left_ms_measured', 'nan')):+.2f} ms after the left one "
            f"(simulated {float(info.get('right_minus_left_ms_simulated', 'nan')):+.2f} ms).")


def write_captions():
    lines = ["# Figure captions (suggested)", "",
             "Generated by `scripts/paper_figures.py`. Vector PDFs for the paper, 300 dpi PNGs for slides.", ""]
    for name, text in CAPTIONS:
        lines += [f"**{name}**", "", text, ""]
    (OUT / "CAPTIONS.md").write_text("\n".join(lines), encoding="utf-8")


def main():
    global TITLES
    ap = argparse.ArgumentParser()
    ap.add_argument("--regen", action="store_true", help="re-run roomcli for all data")
    ap.add_argument("--no-titles", action="store_true", help="omit in-figure titles (use captions)")
    ap.add_argument("--only", default="", help="comma-separated figure name fragments")
    ap.add_argument("--measured", default=str(ROOT / "measurement"), help="output folder of 'roomcli measure' (fig14)")
    args = ap.parse_args()
    TITLES = not args.no_titles
    global MEASURED
    MEASURED = Path(args.measured)
    print("Data:", DATA)
    regenerate(args.regen)
    arows = analysis_rows()
    if not arows:
        print("  note: output/analysis.csv not found (run ctest for the music demos) - some panels will be empty")
    figs = [fig_ir_anatomy, fig_materials, fig_models, fig_sabine_eyring, lambda: fig_studio_foam(arows), fig_car,
            fig_sbir, fig_edc, fig_echo_density, fig_finite_reflector, fig_tail_bug, fig_bedroom, lambda: fig_classroom(arows),
            fig_measured, fig_lowcut_bug]
    names = ["ir", "materials", "models", "sabine", "foam", "car", "sbir", "edc", "echo", "finite", "tail", "bedroom", "classroom",
             "measured", "lowcut"]
    want = [w.strip() for w in args.only.split(",") if w.strip()]
    print("Figures:", OUT)
    for n, fn in zip(names, figs):
        if not want or any(w in n for w in want):
            fn()
    if not want:
        write_captions()


if __name__ == "__main__":
    main()
