"""Reference figures of the default look, drawn with matplotlib.

Usage: python3 make_reference.py [OUT_DIR]   (default: this folder)

They show what CPlotPlot's `light` and `dark` themes should look like
(docs/STYLE_GUIDE.md) and are the target of milestone 1; the library itself
never uses Python. The style files beside this script also work alone:
`plt.style.use("light.mplstyle")`. All data are simulated.
Needs matplotlib, numpy and scipy.
"""
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.gridspec import GridSpec  # noqa: E402
from matplotlib.lines import Line2D  # noqa: E402
from scipy.special import j0  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else HERE
MM = 1 / 25.4
MUTED = {"light": "#5B626B", "dark": "#A7ADB5"}


def cycle():
    return plt.rcParams["axes.prop_cycle"].by_key()["color"]


def save(fig, name, theme):
    fig.savefig(os.path.join(OUT, f"{name}_{theme}.png"))
    plt.close(fig)


def lines(theme):
    """MTF-like curves: colour is the field, dash the direction."""
    c = cycle()
    f = np.linspace(0, 200, 400)
    x = np.clip(f / 210, 0, 1)
    limit = 2 / np.pi * (np.arccos(x) - x * np.sqrt(1 - x * x))
    fig, ax = plt.subplots(figsize=(150 * MM, 90 * MM),
                           layout="constrained")
    ax.plot(f, limit, color=MUTED[theme], lw=1.1, ls=":")
    for i, (name, a, b) in enumerate(
            (("0°", 0.12, 0.12), ("7°", 0.35, 0.6), ("10°", 0.95, 1.7))):
        for k, ls in ((a, "-"), (b, (0, (5, 2)))):
            ax.plot(f, limit * np.exp(-k * (f / 110) ** 2), color=c[i],
                    ls=ls)
    ax.set(xlim=(0, 200), ylim=(0, 1.02), xlabel="Spatial frequency "
           "(cycles/mm)", ylabel="Modulation", title="Polychromatic MTF")
    h = [Line2D([], [], color=c[i], label=n)
         for i, n in enumerate(("Field 0°", "Field 7°", "Field 10°"))]
    h += [Line2D([], [], color=MUTED[theme], label="Tangential"),
          Line2D([], [], color=MUTED[theme], ls=(0, (5, 2)),
                 label="Sagittal"),
          Line2D([], [], color=MUTED[theme], ls=":", lw=1.1,
                 label="Diffraction limit")]
    ax.legend(handles=h, ncols=2, loc="upper right")
    save(fig, "lines", theme)


def beam(theme, cmap):
    """Image with both cross-sections and a read-out (gridspec).

    The image shows I to the power 0.5 or 0.6, so faint rings are visible;
    the cross-sections are linear."""
    rng = np.random.default_rng(1)
    n, half = 221, 420.0
    x = np.linspace(-half, half, n)
    X, Y = np.meshgrid(x, x)
    r = np.hypot(X, Y)
    core = 41.73  # first zero of J0 [um]
    I = j0(2.4048 * r / core) ** 2 * np.exp(-2 * (r / 700) ** 2)
    I = np.clip(I + rng.normal(0, 0.004, I.shape), 0, None)
    I /= I.max()
    m = n // 2
    fig = plt.figure(figsize=(150 * MM, 146 * MM))
    gs = GridSpec(2, 2, figure=fig, width_ratios=(4, 1.05),
                  height_ratios=(1.05, 4), wspace=0.05, hspace=0.05,
                  left=0.115, right=0.975, top=0.975, bottom=0.095)
    im = fig.add_subplot(gs[1, 0])
    top = fig.add_subplot(gs[0, 0], sharex=im)
    side = fig.add_subplot(gs[1, 1], sharey=im)
    info = fig.add_subplot(gs[0, 1])
    im.imshow(np.sqrt(I) if cmap == "viridis" else I ** 0.6, cmap=cmap,
              extent=(-half, half, -half, half), origin="lower",
              interpolation="nearest")
    im.grid(False)
    im.axhline(0, color="w", lw=0.8, ls=(0, (6, 2, 1, 2)), alpha=0.8)
    im.axvline(0, color="w", lw=0.8, ls=(0, (6, 2, 1, 2)), alpha=0.8)
    im.set(xlabel="x (µm)", ylabel="y (µm)")
    top.plot(x, I[m], color=cycle()[0])
    side.plot(I[:, m], x, color=cycle()[0])
    top.tick_params(labelbottom=False)
    side.tick_params(labelleft=False)
    top.set(ylim=(-0.03, 1.05), yticks=(0, 0.5, 1), ylabel="I(x) / I₀")
    side.set(xlim=(-0.03, 1.05), xticks=(0, 0.5, 1), xlabel="I(y) / I₀")
    info.axis("off")
    for y, name, val in ((0.95, "Central diameter", "83.5 µm"),
                         (0.45, "Ring period", "54.5 µm")):
        info.text(0.08, y, name, color=MUTED[theme], va="top", fontsize=8)
        info.text(0.08, y - 0.16, val, va="top", fontsize=13,
                  weight="bold")
    save(fig, f"beam_profile_{cmap}", theme)


def spots(theme):
    """Spot diagrams: equal aspect, one scale for all panels."""
    c = cycle()
    g = np.linspace(-1, 1, 23)
    px, py = (a.ravel() for a in np.meshgrid(g, g))
    s = np.hypot(px, py) <= 1
    px, py = px[s], py[s]
    fig, axes = plt.subplots(1, 3, figsize=(165 * MM, 74 * MM),
                             sharex=True, sharey=True)
    fig.subplots_adjust(left=0.075, right=0.985, top=0.9, bottom=0.235,
                        wspace=0.08)
    waves = (("486 nm", 1.6, "o"), ("588 nm", 0.0, "s"),
             ("656 nm", -1.0, "^"))
    for ax, field, coma in zip(axes, ("0°", "7°", "10°"), (0, 2.6, 4.4)):
        r2 = px ** 2 + py ** 2
        for i, (name, defocus, mark) in enumerate(waves):
            k = 1.2 * r2 + defocus
            ax.scatter(px * k + coma * 2 * px * py * 0.5,
                       py * k + coma * 0.5 * (r2 + 2 * py ** 2) - coma / 2,
                       s=5, marker=mark, color=c[i], linewidths=0,
                       label=name)
        t = np.linspace(0, 2 * np.pi, 200)
        ax.plot(2.8 * np.cos(t), 2.8 * np.sin(t), color=MUTED[theme],
                lw=0.9)
        ax.set(title=f"Field {field}", xlabel="x (µm)", aspect="equal",
               xticks=(-5, 0, 5), yticks=(-5, 0, 5), xlim=(-7, 7), ylim=(-7, 7))
    axes[0].set_ylabel("y (µm)")
    h = axes[0].get_legend_handles_labels()
    h[0].append(Line2D([], [], color=MUTED[theme], lw=0.9))
    h[1].append("Airy disc")
    fig.legend(*h, loc="lower center", ncols=4, frameon=False,
               markerscale=1.8)
    save(fig, "spots", theme)


def bars(theme):
    """Grouped bars and a histogram."""
    c = cycle()
    rng = np.random.default_rng(2)
    fig, (a, b) = plt.subplots(1, 2, figsize=(165 * MM, 72 * MM),
                               layout="constrained")
    names = ("SPH", "COMA", "AST", "FCUR", "DIST")
    v = ((0.8, -0.5, 0.35, 0.6, -0.2), (-0.65, 0.42, -0.2, -0.15, 0.3))
    k = np.arange(5)
    for i, (y, lab) in enumerate(zip(v, ("Surface 1", "Surface 2"))):
        a.bar(k + (i - 0.5) * 0.38, y, 0.35, color=c[i], label=lab)
    a.axhline(0, color=plt.rcParams["axes.edgecolor"], lw=0.8)
    a.grid(axis="x", visible=False)
    a.set(xticks=k, xticklabels=names, ylabel="Coefficient (waves)",
          title="Bars")
    a.legend()
    d = rng.gamma(9, 0.011, 2000)
    b.hist(d, 28, color=c[0], rwidth=0.92)
    b.axvline(np.quantile(d, 0.9), color=c[1], ls=(0, (5, 2)))
    b.annotate("90 %", (np.quantile(d, 0.9), 0.93), (5, 0),
               xycoords=("data", "axes fraction"),
               textcoords="offset points")
    b.set(xlabel="RMS wavefront error (waves)", ylabel="Trials",
          title="Histogram")
    save(fig, "bars", theme)


def polar_surface(theme):
    """Polar axes and a 3D surface."""
    fig = plt.figure(figsize=(165 * MM, 80 * MM))
    a = fig.add_axes((0.045, 0.15, 0.4, 0.68), projection="polar")
    t = np.linspace(0, 2 * np.pi, 721)
    a.plot(t, np.abs(np.cos(t)) ** 3, label="Vertical")
    a.plot(t, 0.75 * np.abs(np.sin(t)) ** 1.5, label="Horizontal")
    a.set(yticks=(0.25, 0.5, 0.75, 1), rlabel_position=22)
    fig.text(0.02, 0.935, "Polar", fontsize=10, weight="bold")
    fig.text(0.53, 0.935, "Surface", fontsize=10, weight="bold")
    a.legend(loc="upper center", bbox_to_anchor=(0.5, -0.1), ncols=2,
             frameon=False)
    s = fig.add_axes((0.5, 0.02, 0.46, 0.94), projection="3d")
    s.patch.set_alpha(0)
    R, T = np.meshgrid(np.linspace(0, 1, 41), np.linspace(0, 2 * np.pi, 145))
    X, Y, r2 = R * np.cos(T), R * np.sin(T), R ** 2
    Z = 0.35 * (6 * r2 ** 2 - 6 * r2 + 1) + 0.25 * (X ** 2 - Y ** 2)
    s.plot_surface(X, Y, Z, cmap="viridis", rcount=41, ccount=145, lw=0,
                   antialiased=False)
    s.set(xlabel="x", ylabel="y", zlabel="OPD (waves)",
          xticks=(-1, 0, 1), yticks=(-1, 0, 1), zticks=(-0.4, 0, 0.4))
    s.view_init(28, -58)
    s.set_box_aspect((1, 1, 0.55), zoom=0.82)
    pane = plt.rcParams["axes.facecolor"]
    for ax in (s.xaxis, s.yaxis, s.zaxis):
        ax.set_pane_color(pane)
        ax._axinfo["grid"].update(color=plt.rcParams["grid.color"],
                                  linewidth=0.6)
    save(fig, "polar_surface", theme)


for theme in ("light", "dark"):
    with plt.style.context(os.path.join(HERE, theme + ".mplstyle")):
        lines(theme)
        beam(theme, "viridis")
        beam(theme, "turbo")
        spots(theme)
        bars(theme)
        polar_surface(theme)
