"""Smith chart of one ATU auto-tune run (plain matplotlib).

Usage:  python smith_tune_example.py trace_40m.txt
trace file: lines "n,topo,L_nH,C_pF,Gre,Gim,swr,fitR,fitX" plus "# Za_true <re> <im>",
as printed by the engine trace program (ATU_AutoTune + truth model: L stages +8 %, residuals 85 nH / 40 pF).
"""
import sys
from pathlib import Path
import numpy as np
import matplotlib.pyplot as plt

plt.rcParams.update({"font.size": 9, "axes.titlesize": 9, "legend.fontsize": 8, "savefig.dpi": 400,
                     "savefig.bbox": "tight", "legend.frameon": False})

trace = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).with_name("trace_40m.txt")
rows, za = [], None
for ln in trace.read_text().splitlines():
    if ln.startswith("# Za_true"):
        a = ln.split(); za = complex(float(a[2]), float(a[3]))
    elif ln[:1].isdigit():
        v = ln.split(",")
        rows.append(dict(n=int(v[0]), topo=v[1], L=int(v[2]), C=int(v[3]), g=complex(float(v[4]), float(v[5])), swr=float(v[6])))

Z0, f = 50.0, 7.074e6
w = 2 * np.pi * f
G = lambda z: (z - Z0) / (z + Z0)
Lv = [2971, 638, 322, 159, 84, 42, 18]
Cv = [675, 329, 163, 74, 41, 18, 10]


def greedy(v, vals):
    take = []
    for i, s in enumerate(vals):
        if v >= s or (i == 6 and v >= s / 2):
            take.append(s); v -= s
        if v <= 0:
            break
    return take


fin = rows[-1]
Lt = (sum(round(s * 1.08) for s in greedy(fin["L"], Lv)) + 85) * 1e-9   # "real" ATU: stages +8 %, residual 85 nH
Ct = (sum(greedy(fin["C"], Cv)) + 40) * 1e-12                           # residual 40 pF


def smith_grid(ax):
    t = np.linspace(0, 2 * np.pi, 400)
    ax.plot(np.cos(t), np.sin(t), color="#555555", lw=0.9, zorder=1)
    for r in (0.2, 0.5, 1, 2, 5):
        c, rad = r / (1 + r), 1 / (1 + r)
        ax.plot(c + rad * np.cos(t), rad * np.sin(t), color="#d4d9de", lw=0.6, zorder=0)
    for x in (0.2, 0.5, 1, 2, 5):
        for sgn in (1, -1):
            gg = G(Z0 * (np.linspace(0, 60, 3000) + 1j * sgn * x))
            ax.plot(gg.real, gg.imag, color="#d4d9de", lw=0.6, zorder=0)
    ax.plot([-1, 1], [0, 0], color="#d4d9de", lw=0.6, zorder=0)
    for r in (0.2, 0.5, 1, 2):
        ax.text((r - 1) / (r + 1) + 0.01, -0.015, f"{r:g}", fontsize=7, color="#6B6B6B", va="top")
    for x, lab in ((1, "+j1"), (-1, "\u2212j1")):
        g1 = (1j * x - 1) / (1j * x + 1)
        ax.text(g1.real * 1.06, g1.imag * 1.06, lab, fontsize=7, color="#6B6B6B", ha="center", va="center")
    ax.set_aspect("equal"); ax.set_xlim(-1.12, 1.12); ax.set_ylim(-1.12, 1.12); ax.axis("off")


def swr_circle(ax, s, lab, ang):
    r = (s - 1) / (s + 1); t = np.linspace(0, 2 * np.pi, 300)
    ax.plot(r * np.cos(t), r * np.sin(t), ls=(0, (3, 2)), color="#6B6B6B", lw=0.8, zorder=1)
    ax.text(r * np.cos(ang) + 0.03, r * np.sin(ang), lab, fontsize=7, color="#6B6B6B", ha="left", va="center")


phase = {1: "start (ATU live)", 2: "probes near bypass", 3: "probes near bypass", 4: "probes near bypass",
         5: "probes near bypass", 6: "band default", 7: "model jump"}
style = {"start (ATU live)": ("#7a7a7a", "s"), "probes near bypass": ("#c27c2c", "^"),
         "band default": ("#2f7d4f", "D"), "model jump": ("#1f5f8b", "o")}

fig, (a1, a2) = plt.subplots(1, 2, figsize=(7.2, 3.9), layout="constrained")

smith_grid(a1); swr_circle(a1, 3.0, "SWR 3", np.deg2rad(40)); swr_circle(a1, 1.2, "1.2", np.deg2rad(-35))
gs = np.array([r["g"] for r in rows])
a1.plot(gs.real, gs.imag, color="#9aa5b1", lw=0.8, zorder=2)
offs = {1: (0.06, 0.03), 2: (0.05, 0.04), 3: (-0.13, -0.02), 4: (0.05, 0.03), 5: (-0.11, -0.05), 6: (0.04, 0.05), 7: (-0.11, -0.13)}
seen = set()
for r in rows:
    ph = phase.get(r["n"], "model jump"); col, mk = style[ph]
    a1.plot(r["g"].real, r["g"].imag, mk, ms=6, mfc=col, mec="white", mew=0.6, zorder=4, label=ph if ph not in seen else None)
    seen.add(ph)
    dx, dy = offs.get(r["n"], (0.05, 0.03))
    a1.text(r["g"].real + dx, r["g"].imag + dy, str(r["n"]), fontsize=8, zorder=5)
a1.set_title(f"   Readings at the TX port: {fin['swr']:.2f}:1 after {len(rows)}", loc="left")
a1.text(0, 1.02, "a", transform=a1.transAxes, fontweight="bold", fontsize=10)

smith_grid(a2); swr_circle(a2, 1.2, "1.2", np.deg2rad(-35))
lam = np.linspace(0, 1, 200)
zL = za + 1j * w * Lt * lam                    # series L at the antenna: constant resistance
z1 = za + 1j * w * Lt
zC = 1 / (1 / z1 + 1j * w * Ct * lam)          # shunt C at the TX side: constant conductance
zin = zC[-1]
a2.plot(G(zL).real, G(zL).imag, color="#c27c2c", lw=1.8, zorder=3, label=f"series L, {Lt*1e9:.0f} nH real (constant R)")
a2.plot(G(zC).real, G(zC).imag, color="#1f5f8b", lw=1.8, ls=(0, (5, 1.5)), zorder=3, label=f"shunt C, {Ct*1e12:.0f} pF real (constant G)")
for z, col, lab, dxy in ((za, "black", f"antenna {za.real:.0f}{za.imag:+.0f}j \u03a9", (0.06, -0.03)),
                         (z1, "#c27c2c", f"after L {z1.real:.0f}{z1.imag:+.0f}j \u03a9", (0.06, 0.05)),
                         (zin, "#1f5f8b", f"TX sees {zin.real:.0f}{zin.imag:+.0f}j \u03a9", (0.08, -0.15))):
    gg = G(z); a2.plot(gg.real, gg.imag, "o", ms=5.5, mfc=col, mec="white", mew=0.6, zorder=5)
    a2.text(gg.real + dxy[0], gg.imag + dxy[1], lab, fontsize=7, zorder=6)
a2.set_title(f"   Result's matching path (ATU S {fin['L']} nH / {fin['C']} pF)", loc="left")
a2.text(0, 1.02, "b", transform=a2.transAxes, fontweight="bold", fontsize=10)

h1, l1 = a1.get_legend_handles_labels(); h2, l2 = a2.get_legend_handles_labels()
fig.legend(h1 + h2, l1 + l2, loc="outside lower center", ncols=3, handlelength=1.8, columnspacing=1.2)
fig.savefig(Path(__file__).with_name("smith_tune_example.png"))
