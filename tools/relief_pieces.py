#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Calcule le jeu de pièces « Relief » : des volumes tournés, éclairés et vus de trois quarts.

Chaque pièce est une surface de révolution décrite par son profil (rayon, hauteur), sauf la
tête du cavalier, une silhouette épaissie. L'image finale est un SVG qui contient un PNG : le
reste du logiciel n'a qu'une sorte de fichier à connaître.

    python3 tools/relief_pieces.py assets/pieces/relief
"""
import base64
import io
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

SIZE, SMOOTH = 320, 2  # côté de l'image, puis suréchantillonnage
TILT, TURN = np.radians(33), np.radians(-28)  # hauteur de la caméra, rotation du cavalier
VIEW = 2.62  # hauteur vue, en unités du modèle
FOOT = [(0, 0), (.60, 0), (.62, .05), (.60, .13), (.52, .17), (.50, .21), (.52, .25), (.46, .31)]
COLORS = {"w": ((.93, .87, .74), (.30, .19, .10)), "b": ((.20, .165, .15), (.02, .015, .015))}


def rounded(points, passes=2):
    """Coupe les angles d'un profil : deux passes suffisent pour que la lumière glisse dessus."""
    for _ in range(passes):
        a, b = points[:-1], points[1:]
        points = np.concatenate([points[:1], np.stack([.8 * a + .2 * b, .2 * a + .8 * b], 1).reshape(-1, 2), points[-1:]])
    return points


def turned(points):
    return rounded(np.array(FOOT + points + [(0, points[-1][1])], float))


PROFILES = {
    "P": turned([(.30, .42), (.21, .62), (.17, .88), (.19, .94), (.33, .97), (.33, 1.02), (.20, 1.06), (.27, 1.13), (.315, 1.25), (.30, 1.37), (.22, 1.47), (.10, 1.525)]),
    "R": turned([(.36, .42), (.30, .66), (.28, 1.02), (.30, 1.10), (.43, 1.14), (.45, 1.20), (.43, 1.50), (.34, 1.50), (.33, 1.38)]),
    "N": turned([(.44, .36), (.45, .42), (.38, .47)]),
    "B": turned([(.33, .42), (.22, .68), (.17, 1.08), (.20, 1.14), (.36, 1.18), (.36, 1.23), (.20, 1.27), (.21, 1.31), (.30, 1.42), (.315, 1.54), (.26, 1.70), (.13, 1.86), (.07, 1.90), (.095, 1.95), (.09, 2.01), (.04, 2.05)]),
    "Q": turned([(.35, .42), (.24, .70), (.18, 1.20), (.21, 1.28), (.38, 1.32), (.38, 1.37), (.22, 1.41), (.23, 1.47), (.32, 1.72), (.415, 1.90), (.36, 1.91), (.30, 1.86), (.20, 1.94), (.09, 1.99), (.11, 2.05), (.105, 2.11), (.05, 2.15)]),
    "K": turned([(.36, .42), (.25, .70), (.19, 1.26), (.22, 1.34), (.39, 1.38), (.39, 1.43), (.23, 1.47), (.24, 1.53), (.36, 1.86), (.37, 1.92), (.28, 1.98), (.10, 2.03)]),
}
# La tête du cavalier, de profil, le nez vers la gauche.
HORSE = np.array([(-.36, .44), (-.33, .62), (-.20, .82), (-.13, 1.00), (-.20, 1.06), (-.33, 1.01), (-.47, .93), (-.56, .97), (-.60, 1.08),
                  (-.55, 1.20), (-.40, 1.38), (-.27, 1.53), (-.20, 1.62), (-.19, 1.80), (-.07, 1.70), (.02, 1.73), (.20, 1.62), (.34, 1.40),
                  (.42, 1.12), (.43, .80), (.40, .44)], float)


def polygon(points, x, y):
    """Distance signée à un polygone fermé, négative dedans."""
    best = np.full(x.shape, 1e9)
    inside = np.zeros(x.shape, bool)
    for (ax, ay), (bx, by) in zip(points, np.roll(points, -1, 0)):
        ex, ey = bx - ax, by - ay
        t = np.clip(((x - ax) * ex + (y - ay) * ey) / max(ex * ex + ey * ey, 1e-12), 0, 1)
        best = np.minimum(best, (x - ax - t * ex) ** 2 + (y - ay - t * ey) ** 2)
        if ey:
            crosses = (ay > y) != (by > y)
            inside ^= crosses & (x < ex * (y - ay) / ey + ax)
    return np.where(inside, -1, 1) * np.sqrt(best)


def box(x, y, z, a, b, c, r=.03):
    dx, dy, dz = abs(x) - a + r, abs(y) - b + r, abs(z) - c + r
    outside = np.sqrt(np.maximum(dx, 0) ** 2 + np.maximum(dy, 0) ** 2 + np.maximum(dz, 0) ** 2)
    return outside + np.minimum(np.maximum(dx, np.maximum(dy, dz)), 0) - r


def distance(kind, x, y, z):
    """y monte, z vient vers l'œil."""
    d = polygon(PROFILES[kind], np.hypot(x, z), y) - .012
    if kind == "K":
        d = np.minimum(d, np.minimum(box(x, y - 2.19, z, .055, .18, .05), box(x, y - 2.22, z, .15, .05, .05)))
    if kind == "B":  # l'entaille de la mitre
        cut = box((x - .18) * .8 + (y - 1.72) * .6, (y - 1.72) * .8 - (x - .18) * .6, z, .035, .22, 1, .01)
        d = np.maximum(d, -cut)
    if kind in "RQ":  # créneaux de la tour, pointes de la dame
        angle, n = np.arctan2(z, x), 6 if kind == "R" else 9
        near = (angle + np.pi / n) % (2 * np.pi / n) - np.pi / n
        r = np.hypot(x, z)
        if kind == "R":
            d = np.maximum(d, -box(r * np.cos(near) - .42, y - 1.48, r * np.sin(near), .16, .12, .055, .01))
        else:
            d = np.minimum(d, np.sqrt((r * np.cos(near) - .385) ** 2 + (y - 1.92) ** 2 + (r * np.sin(near)) ** 2) - .062)
    if kind == "N":
        c, s = np.cos(TURN), np.sin(TURN)
        u, w = c * x + s * z, -s * x + c * z
        flat = polygon(HORSE, u, y)
        thick = .25 - .10 * np.clip((y - .5) / 1.2, 0, 1) - .05 * np.clip(-u - .2, 0, .4)
        r = .11
        a, b = flat + r, abs(w) - thick + r
        head = np.sqrt(np.maximum(a, 0) ** 2 + np.maximum(b, 0) ** 2) + np.minimum(np.maximum(a, b), 0) - r
        eye = np.sqrt((u + .24) ** 2 + (y - 1.36) ** 2 + (abs(w) - thick - .01) ** 2) - .045
        mane = np.maximum(abs(polygon(HORSE, u + .10, y + .02)) - .012, .1 - u - .25 * (y < 1))
        head = np.maximum(head, -np.maximum(mane, abs(abs(w) - thick) - .03))
        d = np.minimum(d, np.maximum(head, -eye))
    return d


def render(kind, color):
    n = SIZE * SMOOTH
    v, h = np.mgrid[0:n, 0:n].astype(float)
    sx, sy = (h + .5) / n * VIEW - VIEW / 2, VIEW / 2 - (v + .5) / n * VIEW
    forward = np.array([0, -np.sin(TILT), -np.cos(TILT)])
    up = np.array([0, np.cos(TILT), -np.sin(TILT)])
    centre = np.array([0, 1.06, 0]) - 4 * forward
    px, py, pz = sx + centre[0], sy * up[1] + centre[1], sy * up[2] + centre[2]
    t, live = np.zeros_like(px), np.ones(px.shape, bool)
    for _ in range(90):
        step = distance(kind, px[live], py[live] + t[live] * forward[1], pz[live] + t[live] * forward[2])
        t[live] += step * .8
        live[live] = (step > 1e-3) & (t[live] < 8)
    hit = t < 7.9
    x, y, z = px[hit], (py + t * forward[1])[hit], (pz + t * forward[2])[hit]
    e = 4e-3
    normal = np.stack([distance(kind, x + e, y, z) - distance(kind, x - e, y, z),
                       distance(kind, x, y + e, z) - distance(kind, x, y - e, z),
                       distance(kind, x, y, z + e) - distance(kind, x, y, z - e)])
    normal /= np.linalg.norm(normal, axis=0) + 1e-9
    key, fill = np.array([-.55, .72, .48]), np.array([.8, .25, .5])
    key, fill = key / np.linalg.norm(key), fill / np.linalg.norm(fill)
    # Une ombre douce : ce que la matière cache le long du rayon vers la lumière.
    shade = np.ones_like(x)
    for reach in (.06, .14, .28, .5, .8):
        gap = distance(kind, x + key[0] * reach + normal[0] * .01, y + key[1] * reach + normal[1] * .01, z + key[2] * reach + normal[2] * .01)
        shade = np.minimum(shade, np.clip(.35 + 7 * gap / reach, .35, 1))
    hollow = np.clip(.4 + 5 * distance(kind, *(np.stack([x, y, z]) + .12 * normal)), .4, 1)
    base, dark = np.array(COLORS[color][0]), np.array(COLORS[color][1])
    lit = np.clip(key @ normal, 0, 1) * shade
    light = (.30 * hollow + .78 * lit + .16 * np.clip(fill @ normal, 0, 1))[:, None]
    half = key - forward
    half /= np.linalg.norm(half)
    gloss = np.clip(half @ normal, 0, 1) ** 60 * shade * (.45 if color == "w" else .38)
    rim = (1 - np.clip(-(forward @ normal), 0, 1)) ** 3 * (.0 if color == "w" else .22)
    rgb = np.clip(dark + (base - dark) * np.clip(light, 0, 1.15) + (gloss + rim)[:, None], 0, 1)
    image = np.zeros((n, n, 4))
    image[hit, :3], image[hit, 3] = rgb ** (1 / 1.12), 1
    # Un trait sombre en bordure : les pièces claires se détachent des cases claires.
    image[..., :3] *= image[..., 3:]
    small = image.reshape(SIZE, SMOOTH, SIZE, SMOOTH, 4).mean((1, 3))
    alpha = small[..., 3:]
    small[..., :3] = np.where(alpha > 0, small[..., :3] / np.maximum(alpha, 1e-6), 0)
    edge = np.pad(alpha[..., 0], 2)
    around = np.minimum.reduce([edge[2 + i:SIZE + 2 + i, 2 + j:SIZE + 2 + j] for i in (-2, 0, 2) for j in (-2, 0, 2)])
    small[..., :3] *= 1 - .55 * (1 - around[..., None])
    return Image.fromarray((small * 255).round().astype("uint8"), "RGBA")


def write(folder, color, kind):
    # Une palette : trois fois plus léger, sans différence visible à cette taille.
    picture = render(kind, color).quantize(256, Image.Quantize.FASTOCTREE)
    data = io.BytesIO()
    picture.save(data, "PNG", optimize=True)
    code = base64.b64encode(data.getvalue()).decode()
    (folder / f"{color}{kind}.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{SIZE}" height="{SIZE}" '
        f'viewBox="0 0 {SIZE} {SIZE}"><image width="{SIZE}" height="{SIZE}" xlink:href="data:image/png;base64,{code}"/></svg>\n')


def main():
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as pool:
        for job in [pool.submit(write, folder, color, kind) for color in "wb" for kind in PROFILES]:
            job.result()


if __name__ == "__main__":
    main()
