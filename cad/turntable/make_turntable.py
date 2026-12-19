"""Laser-cut 200 mm turntable with servo-horn slot centred on the disc.
All dimensions in mm. Values marked PROVISIONAL must be replaced by caliper
measurements of the actual horn before cutting the full disc.
Run: python make_turntable.py   (needs: pip install ezdxf shapely)
Outputs: turntable_200mm.dxf/.svg, horn_fit_coupons.dxf/.svg
"""
import math
from shapely.geometry import Point
from shapely.ops import unary_union
import ezdxf

# ---------------- parameters ----------------
DISC_D        = 200.0   # user requirement
SHEET_T       = 3.0     # cast acrylic, user requirement
KERF          = 0.20    # PROVISIONAL: typical CO2 kerf in 3 mm acrylic; measure with a test cut
CLEARANCE     = 0.10    # fit gap per side between horn and slot wall (snug slip fit)

# Cross horn (SG90 / MG90S style, as in the photo) - ALL PROVISIONAL
HUB_D         = 7.4     # round boss around the spline
LONG_TIP2TIP  = 32.0    # long arm, overall end-to-end length
LONG_ROOT_W   = 5.6     # long arm width where it meets the hub
LONG_TIP_W    = 3.6     # long arm width at the rounded end
SHORT_TIP2TIP = 20.0    # short arm, overall end-to-end length
SHORT_ROOT_W  = 5.6
SHORT_TIP_W   = 4.6
HORN_ROT_DEG  = 0.0     # long arm along X

ARC_RES = 64

def arm(length_tip2tip, root_w, tip_w, angle_deg):
    """Tapered arm with round end = convex hull of root circle and tip circle."""
    a = math.radians(angle_deg)
    tip_c = length_tip2tip / 2 - tip_w / 2          # centre of tip radius
    x, y = tip_c * math.cos(a), tip_c * math.sin(a)
    root = Point(0, 0).buffer(root_w / 2, ARC_RES)
    tip = Point(x, y).buffer(tip_w / 2, ARC_RES)
    return unary_union([root, tip]).convex_hull

def horn_outline(offset):
    r = HORN_ROT_DEG
    parts = [Point(0, 0).buffer(HUB_D / 2, ARC_RES)]
    for ang in (r, r + 180):
        parts.append(arm(LONG_TIP2TIP, LONG_ROOT_W, LONG_TIP_W, ang))
    for ang in (r + 90, r + 270):
        parts.append(arm(SHORT_TIP2TIP, SHORT_ROOT_W, SHORT_TIP_W, ang))
    # small offset so inner corners get a laser-friendly radius
    return unary_union(parts).buffer(offset, ARC_RES, join_style=1)

def slot(clearance):
    # laser removes KERF/2 on each side of the drawn line; a hole grows by KERF/2,
    # so draw the hole smaller by KERF/2 to end with (horn + clearance).
    return horn_outline(clearance - KERF / 2)

def ring_coords(poly):
    return list(poly.exterior.coords)

# ---------------- writers ----------------
def write_dxf(path, items):
    doc = ezdxf.new("R2000", setup=True)
    doc.units = ezdxf.units.MM
    doc.header["$INSUNITS"] = 4
    doc.layers.add("CUT", color=1)        # red
    doc.layers.add("ENGRAVE", color=5)    # blue
    msp = doc.modelspace()
    for kind, data, layer in items:
        if kind == "circle":
            (cx, cy), r = data
            msp.add_circle((cx, cy), r, dxfattribs={"layer": layer})
        elif kind == "poly":
            msp.add_lwpolyline(data, close=True, dxfattribs={"layer": layer})
        elif kind == "rect":
            x0, y0, x1, y1 = data
            msp.add_lwpolyline([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], close=True,
                               dxfattribs={"layer": layer})
        elif kind == "text":
            (x, y), s, h = data
            msp.add_text(s, height=h, dxfattribs={"layer": layer}).set_placement(
                (x, y), align=ezdxf.enums.TextEntityAlignment.MIDDLE_CENTER)
    doc.saveas(path)

def write_svg(path, items, w, h, ox, oy):
    col = {"CUT": "#ff0000", "ENGRAVE": "#0000ff"}
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}mm" height="{h}mm" '
           f'viewBox="0 0 {w} {h}">']
    tx = lambda x: x + ox
    ty = lambda y: oy - y          # SVG Y points down
    for kind, data, layer in items:
        st = f'fill="none" stroke="{col[layer]}" stroke-width="0.1"'
        if kind == "circle":
            (cx, cy), r = data
            out.append(f'<circle cx="{tx(cx):.4f}" cy="{ty(cy):.4f}" r="{r:.4f}" {st}/>')
        elif kind == "poly":
            pts = " ".join(f"{tx(x):.4f},{ty(y):.4f}" for x, y in data)
            out.append(f'<polygon points="{pts}" {st}/>')
        elif kind == "rect":
            x0, y0, x1, y1 = data
            out.append(f'<rect x="{tx(x0):.4f}" y="{ty(y1):.4f}" width="{x1-x0:.4f}" '
                       f'height="{y1-y0:.4f}" {st}/>')
        elif kind == "text":
            (x, y), s, hh = data
            out.append(f'<text x="{tx(x):.3f}" y="{ty(y):.3f}" font-size="{hh*1.4:.2f}" '
                       f'font-family="Arial" text-anchor="middle" dominant-baseline="middle" '
                       f'fill="{col[layer]}">{s}</text>')
    out.append("</svg>")
    open(path, "w").write("\n".join(out))

if __name__ == "__main__":
    R = DISC_D / 2
    # outer edge drawn bigger by KERF/2 so the finished disc is 200.0 mm
    disc = [("circle", ((0, 0), R + KERF / 2), "CUT"),
            ("poly", ring_coords(slot(CLEARANCE)), "CUT"),
            ("text", ((0, R - 10), "0", 4), "ENGRAVE"),          # 0-deg index (long arm is along X)
            ("poly", [(-0.4, R - 2), (0.4, R - 2), (0.4, R - 6), (-0.4, R - 6)], "ENGRAVE")]
    write_dxf("turntable_200mm.dxf", disc)
    write_svg("turntable_200mm.svg", disc, 204, 204, 102, 102)

    # three 30 x 30 fit coupons with different clearances: cut these first
    coupons, x = [], 0.0
    for c in (0.0, 0.10, 0.20):
        coupons += [("rect", (x - 15 - KERF/2, -15 - KERF/2, x + 15 + KERF/2, 15 + KERF/2), "CUT"),
                    ("poly", [(px + x, py) for px, py in ring_coords(slot(c))], "CUT"),
                    ("text", ((x, -12), f"{c:.2f}", 2.5), "ENGRAVE")]
        x += 34
    write_dxf("horn_fit_coupons.dxf", coupons)
    write_svg("horn_fit_coupons.svg", coupons, 104, 34, 17, 17)

    s = slot(CLEARANCE)
    b = s.bounds
    print(f"slot bbox drawn: {b[2]-b[0]:.2f} x {b[3]-b[1]:.2f} mm, centroid "
          f"({s.centroid.x:.4f},{s.centroid.y:.4f}), disc drawn R={R+KERF/2:.2f}")
