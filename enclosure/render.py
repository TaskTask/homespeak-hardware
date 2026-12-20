# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Render an STL-like CadQuery part to PNG views with matplotlib (no GUI)."""
import sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
import numpy as np


def render(part, path, views=((35, -60, "back 3/4"), (-90, -90, "front")), title=""):
    verts, tris = part.val().tessellate(0.05, 0.2)
    v = np.array([(p.x, p.y, p.z) for p in verts])
    t = np.array(tris)
    fig = plt.figure(figsize=(7 * len(views), 5.5))
    light = np.array([0.3, -0.5, 0.8]); light /= np.linalg.norm(light)
    for i, (elev, azim, name) in enumerate(views):
        ax = fig.add_subplot(1, len(views), i + 1, projection="3d")
        tri = v[t]
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        shade = 0.35 + 0.6 * np.clip(np.abs(n @ light), 0, 1)
        pc = Poly3DCollection(tri, facecolors=np.c_[shade * 0.35, shade * 0.38, shade * 0.42, np.ones(len(shade))],
                              edgecolors="none")
        ax.add_collection3d(pc)
        mn, mx = v.min(0), v.max(0)
        ax.set_xlim(mn[0], mx[0]); ax.set_ylim(mn[1], mx[1]); ax.set_zlim(mn[2], mx[2])
        ax.set_box_aspect(tuple(mx - mn), zoom=0.95); ax.set_proj_type("ortho")
        ax.view_init(elev, azim); ax.set_axis_off(); ax.set_title(name)
    fig.suptitle(title); fig.tight_layout(); fig.savefig(path, dpi=110); plt.close(fig)


if __name__ == "__main__":
    import bezel_test_plate as tp
    render(tp.build(), sys.argv[1] if len(sys.argv) > 1 else "out/nightstand_test_plate.png",
           views=((90, -90, "back, as the board drops in (USB-C left)"), (40, -60, "back 3/4"),
                  (-90, 90, "front (prints on the bed)")),
           title="Nightstand bezel test plate")


def render_assembly(parts, colors, path, views, title=""):
    """parts: {name: Workplane}; colors: {name: (r, g, b)}."""
    tris, cols = [], []
    for name, part in parts.items():
        verts, idx = part.val().tessellate(0.1, 0.3)
        v = np.array([(p.x, p.y, p.z) for p in verts])
        tris.append(v[np.array(idx)])
        cols += [colors[name]] * len(idx)
    tri = np.concatenate(tris)
    base = np.array(cols)
    allv = tri.reshape(-1, 3)
    mn, mx = allv.min(0), allv.max(0)
    fig = plt.figure(figsize=(6.5 * len(views), 6))
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    for i, (elev, azim, name) in enumerate(views):
        ax = fig.add_subplot(1, len(views), i + 1, projection="3d")
        e, a = np.radians(elev), np.radians(azim)
        cam = np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)])
        light = cam + np.array([0.2, -0.2, 0.6]); light /= np.linalg.norm(light)
        shade = 0.35 + 0.65 * np.clip(n @ light, 0, 1)
        fc = np.c_[base * shade[:, None], np.ones(len(shade))]
        ax.add_collection3d(Poly3DCollection(tri, facecolors=fc, edgecolors="none"))
        ax.set_xlim(mn[0], mx[0]); ax.set_ylim(mn[1], mx[1]); ax.set_zlim(mn[2], mx[2])
        ax.set_box_aspect(tuple(mx - mn), zoom=0.9); ax.set_proj_type("ortho")
        ax.view_init(elev, azim); ax.set_axis_off(); ax.set_title(name)
    fig.suptitle(title); fig.tight_layout(); fig.savefig(path, dpi=100); plt.close(fig)
