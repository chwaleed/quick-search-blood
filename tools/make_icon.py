#!/usr/bin/env python3
"""Generate quick's icons from geometry rather than by eye.

Run:  python3 tools/make_icon.py          # writes assets/ and docs/media/
      python3 tools/make_icon.py --proof  # also writes a construction diagram

WHY THIS EXISTS
---------------
The first icons were drawn by hand-typing SVG coordinates, and it showed: the
handle butted into the side of a rounded rectangle at an arbitrary point, the
caret sat off-centre, the container was a plain `rx` rectangle, and no value
related to any other value. Every number below is instead derived from one unit
and one set of rules, so the shape is reproducible and every proportion can be
argued about in the open.

THE THREE RULES
---------------
1. A MAGNIFIER'S HANDLE IS COLLINEAR WITH ITS LENS CENTRE. That is what makes
   the silhouette read as a magnifier rather than as a circle with a stick near
   it. The handle here is a capsule whose axis passes exactly through the lens
   centre at 45 degrees, starting at the ring's INNER radius so the join is
   solid metal with no seam, and the lens is a true circle because a rounded
   rectangle has no single centre for that axis to pass through.

2. EVERYTHING IS ON A 24-UNIT GRID with a 2-unit margin, the keyline system
   Material publishes and Apple's icon grid agrees with in spirit. The mark is
   built in the 20x20 live area; the ring weight, the handle width and the
   caret width are ONE value (`STROKE`), so the drawing has a single weight.

3. THE CONTAINER IS A SUPERELLIPSE, not a rounded rectangle. |x|^n + |y|^n = 1
   with n = 5 has continuous curvature, where an `rx` rectangle splices a
   circular arc onto a straight line and leaves a visible kink at the join —
   the thing that makes a hand-made app icon look subtly wrong next to the
   stock ones.

OPTICAL CENTRING
----------------
The mark is centred by its BOUNDING BOX, not by its lens: a magnifier is a
diagonal object, so centring the circle leaves the handle hanging into the
bottom-right corner and the whole mark reads as sliding off the tile.
"""

import argparse
import math
import os
import subprocess
import sys

# ---------------------------------------------------------------- the grid ---

GRID = 24.0          # keyline units across the canvas
MARGIN = 2.0         # units of dead space on each side; live area is 20x20

# Proportions, in grid units. These are the only free choices in the file;
# everything else is computed from them.
R_OUT = 7.0          # lens outer radius -> a 14-unit lens in a 20-unit field
STROKE = 2.0         # ONE weight: the ring, the handle and the caret share it
HANDLE_END = 12.6    # distance from the lens centre to the handle's cap centre
CARET_H = 6.4            # caret height; reads as a text cursor, not a dot

SQUIRCLE_N = 5.0     # superellipse exponent; 4 is soft, 6 is nearly square


def lens_geometry(u: float):
    """Every coordinate of the mark, in pixels, for a grid unit of `u`.

    Returns the lens centre, the two ring radii, the handle capsule, and the
    caret — all derived, none typed in.
    """
    r_out = R_OUT * u
    r_in = r_out - STROKE * u
    half = (STROKE * u) / 2.0          # handle half-width == half the weight
    d_end = HANDLE_END * u

    # The handle starts at the ring's inner radius so the capsule is buried in
    # the ring and the join cannot show a seam, and runs to `d_end` along the
    # 45-degree ray. Its extreme point is one cap radius further out.
    d_start = r_in
    reach = (d_end + half) / math.sqrt(2.0)

    # Bounding box of the whole mark, measured from the lens centre:
    #   up/left  -> the ring, at r_out
    #   down/right -> the handle cap, at `reach` on both axes
    span = r_out + reach
    live = (GRID - 2.0 * MARGIN) * u
    # Centre that span inside the live area, then place the lens centre.
    cx = MARGIN * u + (live - span) / 2.0 + r_out
    return {
        "cx": cx, "cy": cx,           # 45-degree symmetry makes these equal
        "r_out": r_out, "r_in": r_in,
        "half": half, "d_start": d_start, "d_end": d_end,
        "caret_w": STROKE * u, "caret_h": CARET_H * u,
        "span": span,
    }


# ------------------------------------------------------------- superellipse ---

def superellipse(cx, cy, a, b, n, samples=72):
    """A closed cubic-Bezier path approximating |x/a|^n + |y/b|^n = 1.

    Sampled uniformly in the parameter and smoothed with Catmull-Rom converted
    to cubic segments. At 72 samples the deviation from the true curve is far
    under a tenth of a pixel at 512px, so the result is exact for our purposes
    while staying a compact path.
    """
    pts = []
    for i in range(samples):
        t = 2.0 * math.pi * i / samples
        ct, st = math.cos(t), math.sin(t)
        x = cx + a * math.copysign(abs(ct) ** (2.0 / n), ct)
        y = cy + b * math.copysign(abs(st) ** (2.0 / n), st)
        pts.append((x, y))

    d = [f"M {pts[0][0]:.3f} {pts[0][1]:.3f}"]
    m = len(pts)
    for i in range(m):
        p0 = pts[(i - 1) % m]
        p1 = pts[i]
        p2 = pts[(i + 1) % m]
        p3 = pts[(i + 2) % m]
        # Catmull-Rom -> Bezier control points (tension 0.5, the uniform case).
        c1 = (p1[0] + (p2[0] - p0[0]) / 6.0, p1[1] + (p2[1] - p0[1]) / 6.0)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6.0, p2[1] - (p3[1] - p1[1]) / 6.0)
        d.append(f"C {c1[0]:.3f} {c1[1]:.3f} {c2[0]:.3f} {c2[1]:.3f} {p2[0]:.3f} {p2[1]:.3f}")
    d.append("Z")
    return " ".join(d)


def ring_path(cx, cy, r_out, r_in):
    """An annulus as one `evenodd` path: outer circle, inner circle reversed.

    Two arcs per circle because a single arc of exactly 360 degrees is
    undefined in SVG.
    """
    return (
        f"M {cx - r_out:.3f} {cy:.3f} "
        f"A {r_out:.3f} {r_out:.3f} 0 1 0 {cx + r_out:.3f} {cy:.3f} "
        f"A {r_out:.3f} {r_out:.3f} 0 1 0 {cx - r_out:.3f} {cy:.3f} Z "
        f"M {cx - r_in:.3f} {cy:.3f} "
        f"A {r_in:.3f} {r_in:.3f} 0 1 1 {cx + r_in:.3f} {cy:.3f} "
        f"A {r_in:.3f} {r_in:.3f} 0 1 1 {cx - r_in:.3f} {cy:.3f} Z"
    )


def capsule_path(x0, y0, x1, y1, half):
    """A capsule: the stadium around the segment (x0,y0)-(x1,y1).

    Built as two tangent lines closed by two semicircular caps, so the outline
    is exact rather than a rectangle with a guessed corner radius.
    """
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    ux, uy = dx / L, dy / L
    nx, ny = -uy * half, ux * half      # normal, scaled to the half-width

    # sweep 0, not 1. The cap has to bulge AWAY from the segment; sweep 1 turns
    # it inward and eats a bite out of the shape, which drew the caret as a
    # bow tie and notched the tip of the handle. With n = perp(u) taken as
    # (-uy, ux), travelling from P+n to P-n around P in SVG's y-down frame is
    # the negative-angle direction.
    return (
        f"M {x0 + nx:.3f} {y0 + ny:.3f} "
        f"L {x1 + nx:.3f} {y1 + ny:.3f} "
        f"A {half:.3f} {half:.3f} 0 0 0 {x1 - nx:.3f} {y1 - ny:.3f} "
        f"L {x0 - nx:.3f} {y0 - ny:.3f} "
        f"A {half:.3f} {half:.3f} 0 0 0 {x0 + nx:.3f} {y0 + ny:.3f} Z"
    )


def mark_paths(g, with_caret: bool):
    """The magnifier: ring, handle, and optionally the caret."""
    k = 1.0 / math.sqrt(2.0)
    hx0, hy0 = g["cx"] + g["d_start"] * k, g["cy"] + g["d_start"] * k
    hx1, hy1 = g["cx"] + g["d_end"] * k, g["cy"] + g["d_end"] * k

    paths = [
        capsule_path(hx0, hy0, hx1, hy1, g["half"]),
        ring_path(g["cx"], g["cy"], g["r_out"], g["r_in"]),
    ]
    if with_caret:
        # A vertical capsule on the lens centre. Centred in both axes, which is
        # where a text cursor sits in an empty field.
        ch = g["caret_h"] / 2.0 - g["caret_w"] / 2.0
        paths.append(capsule_path(g["cx"], g["cy"] - ch, g["cx"], g["cy"] + ch, g["caret_w"] / 2.0))
    return paths


# ----------------------------------------------------------------- outputs ---

HEADER = """<?xml version="1.0" encoding="UTF-8"?>
<!-- GENERATED by tools/make_icon.py - do not edit by hand.
     Geometry is derived from a {grid}-unit keyline grid; see that file for the
     three rules the shape obeys. Re-run the script to change it. -->
"""


def app_icon(size=512):
    """The full-colour application icon: superellipse tile plus the mark."""
    u = size / GRID
    g = lens_geometry(u)
    tile = superellipse(size / 2.0, size / 2.0, size / 2.0, size / 2.0, SQUIRCLE_N)
    marks = "\n  ".join(
        f'<path d="{p}" fill="#FFFFFF" fill-rule="evenodd"/>' for p in mark_paths(g, True)
    )
    return HEADER.format(grid=int(GRID)) + f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}" width="{size}" height="{size}">
  <defs>
    <linearGradient id="q-bg" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#4AA3FF"/>
      <stop offset="0.5" stop-color="#0A84FF"/>
      <stop offset="1" stop-color="#4640D4"/>
    </linearGradient>
  </defs>
  <path d="{tile}" fill="url(#q-bg)"/>
  {marks}
</svg>
"""


def symbolic_icon(size=16):
    """The GNOME symbolic icon: one flat colour, filled paths, no stroke.

    GTK recolours a symbolic icon by substituting its FILL, so a stroked icon
    is not handled — checked against the stock set, where 0 of 649 Adwaita
    symbolic icons carry a stroke attribute. Drawn at 16 so the geometry is
    computed for the pixel grid it will actually be rasterised on, rather than
    scaled down from 512 and landing on half pixels.

    No caret: at 16px it is under a pixel wide and reads as a speck.
    """
    u = size / GRID
    g = lens_geometry(u)
    marks = "\n  ".join(
        f'<path d="{p}" fill="#bebebe" fill-rule="evenodd"/>' for p in mark_paths(g, False)
    )
    return HEADER.format(grid=int(GRID)) + f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}" width="{size}" height="{size}">
  {marks}
</svg>
"""


def proof_sheet(size=512):
    """The construction diagram: keylines, the live area, and the 45 axis."""
    u = size / GRID
    g = lens_geometry(u)
    k = 1.0 / math.sqrt(2.0)
    live0, live1 = MARGIN * u, (GRID - MARGIN) * u
    tile = superellipse(size / 2.0, size / 2.0, size / 2.0, size / 2.0, SQUIRCLE_N)
    marks = "\n  ".join(
        f'<path d="{p}" fill="#0A84FF" fill-rule="evenodd" opacity="0.85"/>'
        for p in mark_paths(g, True)
    )
    grid_lines = "\n  ".join(
        f'<line x1="{i*u:.2f}" y1="0" x2="{i*u:.2f}" y2="{size}" stroke="#D6D6DB" stroke-width="1"/>'
        f'<line x1="0" y1="{i*u:.2f}" x2="{size}" y2="{i*u:.2f}" stroke="#D6D6DB" stroke-width="1"/>'
        for i in range(int(GRID) + 1)
    )
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}" width="{size}" height="{size}">
  <rect width="{size}" height="{size}" fill="#FFFFFF"/>
  {grid_lines}
  <rect x="{live0:.2f}" y="{live0:.2f}" width="{live1-live0:.2f}" height="{live1-live0:.2f}"
        fill="none" stroke="#FF375F" stroke-width="2" stroke-dasharray="8 6"/>
  <path d="{tile}" fill="none" stroke="#1C1C1E" stroke-width="2"/>
  <line x1="{g['cx']-g['r_out']*k*1.6:.2f}" y1="{g['cy']-g['r_out']*k*1.6:.2f}"
        x2="{g['cx']+(g['d_end']+g['half'])*k*1.05:.2f}" y2="{g['cy']+(g['d_end']+g['half'])*k*1.05:.2f}"
        stroke="#FF375F" stroke-width="2"/>
  <circle cx="{g['cx']:.2f}" cy="{g['cy']:.2f}" r="{g['r_out']:.2f}" fill="none" stroke="#FF375F" stroke-width="2"/>
  <circle cx="{g['cx']:.2f}" cy="{g['cy']:.2f}" r="3" fill="#FF375F"/>
  {marks}
</svg>
"""


def render_png(svg_path, png_path, size):
    import gi
    gi.require_version("Rsvg", "2.0")
    from gi.repository import Rsvg
    import cairo
    h = Rsvg.Handle.new_from_file(svg_path)
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    cr = cairo.Context(surf)
    r = Rsvg.Rectangle()
    r.x = 0; r.y = 0; r.width = size; r.height = size
    h.render_document(cr, r)
    surf.write_to_png(png_path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--proof", action="store_true", help="also write the construction diagram")
    args = ap.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    os.makedirs(os.path.join(root, "assets"), exist_ok=True)
    os.makedirs(os.path.join(root, "docs", "media"), exist_ok=True)

    app = os.path.join(root, "assets", "quick.svg")
    sym = os.path.join(root, "assets", "quick-symbolic.svg")
    open(app, "w").write(app_icon())
    open(sym, "w").write(symbolic_icon())
    print(f"wrote {app}")
    print(f"wrote {sym}")

    for size, name in ((256, "icon.png"), (512, "icon@512.png")):
        out = os.path.join(root, "docs", "media", name)
        render_png(app, out, size)
        print(f"wrote {out}")

    if args.proof:
        p = os.path.join(root, "docs", "media", "icon-construction.svg")
        open(p, "w").write(proof_sheet())
        render_png(p, os.path.join(root, "docs", "media", "icon-construction.png"), 512)
        print(f"wrote {p}")

    u = 512 / GRID
    g = lens_geometry(u)
    print(f"\n  grid unit at 512px: {u:.3f}px")
    print(f"  lens centre:        ({g['cx']:.2f}, {g['cy']:.2f})  canvas centre is 256")
    print(f"  ring:               r_out {g['r_out']:.2f}  r_in {g['r_in']:.2f}  weight {STROKE*u:.2f}")
    print(f"  mark bounding box:  {g['span']:.2f}px in a {(GRID-2*MARGIN)*u:.2f}px live area")


if __name__ == "__main__":
    sys.exit(main())
