# sign.py : "auxdealer" signed with a silver paint marker. The strokes are written here by hand, as the way of the pen.
# tex/sign.png: red = how thick the paint lies, green = streaks along the stroke, blue = its round top, alpha = where there is paint
import os, sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
here = os.path.dirname(os.path.abspath(__file__)); W, H, SS = 1800, 700, 2
# x, y (1 = height of a small letter, 0 = the line)
word = [(1.05, 1.95), (.40, 2.25), (-.45, 1.75), (-.80, .70), (-.42, -.08), (.30, .10), (.98, 1.20), (1.42, 2.30), (1.24, 1.00), (1.30, .12), (1.58, .16), (1.98, 1.02), (1.90, .34), (2.08, .04), (2.38, .36), (2.62, .96),
        (2.55, .28), (2.74, .04), (3.04, .42), (3.22, .82), (3.40, .58), (3.52, .12), (3.84, .10), (4.30, .52), (4.50, .80), (4.14, .76), (3.96, .32), (4.18, .02), (4.54, .42), (5.02, 2.00), (5.20, 2.95), (4.92, 3.05), (4.70, 1.70), (4.72, .30), (4.96, .04),
        (5.32, .38), (5.40, .70), (5.22, .64), (5.18, .18), (5.42, .04), (5.80, .44), (6.04, .70), (5.78, .64), (5.68, .20), (5.86, .04), (6.12, .40), (6.24, .68), (6.20, .20), (6.40, .06), (6.80, .70), (7.30, 2.20), (7.40, 3.20), (7.08, 3.05), (6.82, 1.45), (6.84, .22), (7.06, .06),
        (7.36, .36), (7.42, .62), (7.26, .56), (7.24, .14), (7.48, .06), (7.78, .42), (7.94, .70), (8.12, .60), (8.18, .28), (8.42, .16), (9.10, .55), (10.0, 1.12), (10.62, 1.16), (10.40, .62), (8.80, -.14), (5.80, -.72), (2.90, -1.02), (1.75, -1.26), (2.60, -1.46), (5.60, -1.24), (8.90, -.62)]
cross = [(4.02, 1.32), (3.50, .66), (3.02, -.06), (2.66, -.52)]
def curve(p, n=60):      # Catmull-Rom through the points, centripetal
    p = np.array(p, float); p = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]]); out = []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        t = np.cumsum([0] + [max(1e-3, np.hypot(*(v - u))) ** .5 for u, v in ((a, b), (b, c), (c, d))]); x = np.linspace(t[1], t[2], n, endpoint=False)[:, None]
        l = lambda u, v, i, j: (t[j] - x) / (t[j] - t[i]) * u + (x - t[i]) / (t[j] - t[i]) * v
        A, B, C = l(a, b, 0, 1), l(b, c, 1, 2), l(c, d, 2, 3); D, E = l(A, B, 0, 2), l(B, C, 1, 3); out.append(l(D, E, 1, 2))
    return np.vstack(out)
rng = np.random.default_rng(8); h, w = H * SS, W * SS; k = w / 13.5; thick, streak = np.zeros((h, w), np.float32), np.zeros((h, w), np.float32); bead = np.zeros((h, w), np.float32)
grain = gaussian_filter(rng.normal(size=4096), 1.3); grain /= np.abs(grain).max()
for pts, base, tail in ((word, .088, .22), (cross, .084, .30)):
    c = curve(pts); d = np.hypot(*np.diff(c, axis=0, prepend=c[:1]).T); s = np.cumsum(d); q = np.arange(0, s[-1], .010); c = np.stack([np.interp(q, s, c[:, i]) for i in (0, 1)], 1)
    c[:, 0] += .24 * c[:, 1]; c[:, 1] += .035 * c[:, 0] + .020 * np.sin(c[:, 0] * 2.1)                                      # slant, and a hand is never even
    v = np.gradient(gaussian_filter(c, (6, 0)), axis=0); bend = np.abs(np.gradient(np.unwrap(np.arctan2(v[:, 1], v[:, 0])))) / .010; slow = gaussian_filter(np.clip(bend / 7, 0, 1), 9)
    down = np.clip(-v[:, 1] / (np.hypot(*v.T) + 1e-9), -1, 1); end = np.clip((q[-1] - q) / 1.6, 0, 1); r = base * (1 + .24 * down + .22 * slow) * (tail + (1 - tail) * end ** .7) * np.clip(.75 + q / .3, 0, 1)
    dry = np.clip(1 - .55 * (1 - slow) * np.clip(q / q[-1] * 1.5 - .5, 0, 1), .3, 1)                          # the paint runs thin where the hand is fast
    for i, ((x, y), R) in enumerate(zip(c, r * k)):
        cx, cy = (x + 1.25) * k, h * .70 - y * k; a, b = int(max(cy - R - 2, 0)), int(min(cy + R + 3, h)); e, f = int(max(cx - R - 2, 0)), int(min(cx + R + 3, w))
        if a >= b or e >= f: continue
        yy, xx = np.mgrid[a:b, e:f]; dx, dy = xx - cx, yy - cy; m = np.clip(R - np.hypot(dx, dy) + .5, 0, 1); n = v[i] / (np.hypot(*v[i]) + 1e-9); side = (dx * n[1] + dy * n[0]) / max(R, 1)
        t = thick[a:b, e:f]; np.maximum(t, m * dry[i], out=t); u = bead[a:b, e:f]; np.maximum(u, np.sqrt(np.clip(1 - (dx * dx + dy * dy) / (R * R), 0, 1)) * min(R / (.09 * k), 1.2) / 1.2, out=u); st = streak[a:b, e:f]; on = m > .5; st[on] = (.5 + .5 * grain[((side[on] * 34 + 200).astype(int)) % 4096] * .4 + .22 * np.abs(side[on]) ** 6)
small = lambda a: np.asarray(Image.fromarray(a).resize((W, H), Image.LANCZOS)).clip(0, 1)
t, s, o = small(thick), small(streak), small(gaussian_filter(bead, 2.5)); alpha = np.clip(t * 2.2, 0, 1); u8 = lambda a: (a * 255 + .5).astype(np.uint8)
os.makedirs(f'{here}/tex', exist_ok=True); Image.fromarray(np.dstack([u8(t), u8(s), u8(o), u8(alpha)])).save(f'{here}/tex/sign.png')
y, x = np.nonzero(alpha > .1); print('paint covers', x.min(), y.min(), x.max(), y.max(), 'of', W, H)
