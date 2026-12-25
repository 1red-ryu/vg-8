# textures.py <view> <w0|w1|w2|w3> : ink.png (print), wear.png (r fine scratches, g bare metal, b dust and smears) at 3 x the editor size
# The stages are the same case at different ages: every scratch has a time when it is made, and stays
import sys, os, zlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter
from layout import *
name, look = sys.argv[1:3]; K = 3; here = os.path.dirname(os.path.abspath(__file__)); out = f'{here}/tex'; os.makedirs(out, exist_ok=True)
rng = np.random.default_rng(zlib.crc32(name.replace('pedals', 'mouse').encode())); L = view('blank' if name == 'module' else name); T = AGE[look]
if name == 'module': W, H = 640, 900
w, h = W * K, H * K
F = 'C:/Windows/Fonts/'
COL = dict(w=(226, 226, 220), o=(236, 142, 38), k=(12, 12, 12), d=(70, 70, 70))
ink = Image.new('RGBA', (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(ink)
def put(s, x, y, size, col, bold=True, align='c', stretch=1.0, font=None, target=None):
    f = ImageFont.truetype(F + (font or ('arialbd.ttf' if bold else 'arial.ttf')), int(size * K * 4 * .92)); b = f.getbbox(s)
    im = Image.new('L', (b[2] + 8, b[3] + 8), 0); ImageDraw.Draw(im).text((0, 0), s, font=f, fill=255); im = im.crop((b[0], b[1], b[2], b[3]))
    im = im.resize((max(1, int(im.width / 4 * stretch)), max(1, im.height // 4)), Image.LANCZOS)
    X = x * K - (im.width / 2 if align == 'c' else 0); Y = y * K - im.height / 2
    (target or ink).paste(Image.new('RGBA', im.size, col + (255,)), (int(round(X)), int(round(Y))), im)
def emblem(e, target, text, lines=True):
    x, y, ww = e['x'], e['y'], e['w']; u = ww / 190; D = ImageDraw.Draw(target)
    if lines:
        # a V drawn as a wire frame, in two depths
        P = lambda q, dx=0, dy=0: [((x + (a - 95 + dx) * u) * K, (y + (b - 50 + dy) * u) * K) for a, b in q]
        V = [(4, 22), (74, 10), (84, 26), (64, 32), (104, 78), (128, 20), (112, 18), (128, 2), (186, -8), (178, 8), (160, 10), (112, 102), (92, 102), (34, 36), (14, 38)]
        for dx, dy in ((0, 0), (7, -7)): D.line(P(V + V[:1], dx, dy), fill=COL['o'] + (255,), width=max(2, int(1.3 * K * u)), joint='curve')
        for a, b in V: D.line(P([(a, b), (a + 7, b - 7)]), fill=COL['o'] + (255,), width=max(2, int(1.0 * K * u)))
    if text:
        if name != 'classic': put(text, x, y + 6 * u, 46 * u, COL['w'], font='timesbd.ttf', stretch=1.25 if len(text) < 5 else .95, target=target); return
        for s, dy, sz, st in (('V-Guitar', -8, 26, 1.42), ('System', 13, 21, 1.42), (text, 34, 24, 1.42)): put(s, x, y + dy * u, sz * u, COL['w'], font='timesbd.ttf', stretch=st, target=target)
for i in L['ink']:
    c = COL.get(i.get('col', 'w'))
    if i['kind'] == 'text':
        if i['box']: b = i['box']; d.rectangle([b[0] * K, b[1] * K, (b[0] + b[2]) * K, (b[1] + b[3]) * K], fill=COL['w'] + (255,))
        put(i['s'], i['x'], i['y'], i['h'], c, i['bold'], i['align'], i['stretch'])
    elif i['kind'] == 'line': d.line([v * K for v in i['p']], fill=c + (255,), width=max(2, round(i['w'] * K)))
    elif i['kind'] == 'dot': d.ellipse([(i['x'] - i['r']) * K, (i['y'] - i['r']) * K, (i['x'] + i['r']) * K, (i['y'] + i['r']) * K], fill=c + (255,))
    elif i['kind'] == 'tri':
        a = np.radians(i['deg']); r = i['r']; R = lambda x, y: ((i['x'] + x * np.cos(a) - y * np.sin(a)) * K, (i['y'] + x * np.sin(a) + y * np.cos(a)) * K)
        d.polygon([R(0, -r), R(r, r * .8), R(-r, r * .8)], fill=c + (255,))
    elif i['kind'] == 'emblem': emblem(i, ink, None)

noise = lambda s, seed=0: (lambda n: (n - n.min()) / (n.max() - n.min()))(gaussian_filter(rng.standard_normal((h // 2, w // 2)).astype(np.float32), s / 2, mode='wrap'))
up = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((w, h), Image.BILINEAR))
A = lambda im: np.asarray(im, np.float32) / 255
def strokes(n, length, width, alpha, where=None, straight=.02, angle=None):
    im = Image.new('L', (w, h), 0); q = ImageDraw.Draw(im)
    for _ in range(n):
        born = rng.random()
        if where is not None: cx, cy, sx, sy = where[rng.integers(len(where))]; x, y = cx * K + rng.normal(0, sx * K), cy * K + rng.normal(0, sy * K)
        else: x, y = rng.uniform(0, w), rng.uniform(0, h)
        a = rng.uniform(0, np.pi) if angle is None else rng.normal(*angle); l = rng.exponential(length * K); bend = rng.normal(0, straight); v = int(np.clip(rng.normal(alpha, alpha * .4), 8, 255)); p = [(x, y)]; m = max(3, int(l / 14))
        for k in range(m): a += bend; x += np.cos(a) * l / m; y += np.sin(a) * l / m; p.append((x, y))
        wd = rng.uniform(*width, m)
        if born > T: continue
        for k in range(m): q.line([p[k], p[k + 1]], fill=int(v * (np.sin(np.pi * (k + .7) / (m + .4)) ** .6)), width=max(1, int(round(wd[k]))))
    return A(im)
feet = [(320, 40, 300, 30), (320, 860, 300, 20), (20, 450, 10, 400), (620, 450, 10, 400)] if name == 'module' else [(x, 500, 60, 95) for x in PEDAL] if name == 'classic' else [(600, 375, 480, 14), (1060, 200, 50, 70), (600, 655, 520, 6)]
hands = [(966, 144, 70, 60), (1074, 144, 40, 40), (232, 732, 26, 20), (490, 732, 26, 20)]
fine = np.clip(strokes(620, 42, (1, 1.4), 60) + strokes(520, 55, (1, 1.6), 85, feet, angle=(1.35, .5)) + strokes(26, 260, (1, 1.5), 70, straight=.004) + strokes(150, 28, (1, 2), 95, hands), 0, 1)
deep = strokes(15, 50, (1.5, 3), 225, feet, .015) + strokes(6, 80, (1.2, 2.6), 210, None, .008) + strokes(34, 8, (1.5, 4), 220, feet)
# chips where the paint has flaked off: round the rim, more with the years
n1, n2 = up(noise(9)), up(noise(2.6)); yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) / K
edge = np.interp(yy, (5, 650), (62, 10)); top = np.where(yy < 653, np.minimum.reduce([np.abs(xx - edge), np.abs(xx - W + edge), np.abs(yy - 5), np.abs(yy - 650)]), np.minimum.reduce([np.abs(xx - 4), np.abs(xx - W + 4), np.abs(yy - 658), np.abs(yy - H + 4)]))
rim = np.minimum.reduce([xx, W - xx, yy, H - yy]) if name == 'module' else top
corner = np.minimum.reduce([np.hypot(xx - a, yy - b) for a, b in ([(5, 5), (635, 5), (5, 895), (635, 895)] if name == 'module' else [(62, 5), (1138, 5), (10, 650), (1190, 650)])])
chip = np.maximum((n1 * .62 + n2 * .38 > .74 - .13 * T + np.clip(rim, 0, 60) * .010) & (rim < 24), (n1 * .55 + n2 * .45 > .62 - .19 * T + corner * .0075) & (corner < 40)).astype(np.float32)
deep = np.clip(gaussian_filter(np.maximum(np.clip(deep, 0, 1), chip), .5), 0, 1)
smear = up(noise(70)) * .55 + up(noise(18)) * .45; dust = gaussian_filter((rng.random((h, w)) > .99985).astype(np.float32), .9) * 4
dirt = np.clip((smear - .42) * 1.7, 0, 1) * (.3 + .5 * T) + np.clip(dust, 0, 1) * .35
# print that has been walked on
a = np.asarray(ink).copy(); gone = np.clip((up(noise(3)) * .6 + up(noise(26)) * .4 - .74 + .14 * T) * 9, 0, 1) * .8; keep = 1 - np.clip(gone + fine * .9 + deep, 0, 1)
a[..., 3] = (a[..., 3] * np.clip(keep, .0, 1)).astype(np.uint8); ink = Image.fromarray(a)
ink.save(f'{out}/{name}-{look}-ink.png')
Image.fromarray((np.clip(np.stack([fine, deep, dirt], 2), 0, 1) * 255).astype(np.uint8)).save(f'{out}/{name}-{look}-wear.png')
# the name of the unit changes with the switch, so it is laid over in the plugin
for unit, s in (('vg8', 'VG-8'), ('ex', 'VG-8EX')):
    for e in [i for i in L['ink'] if i['kind'] == 'emblem']:
        im = Image.new('RGBA', (w, h), (0, 0, 0, 0)); emblem(e, im, s, False); a = np.asarray(im).copy(); a[..., 3] = (a[..., 3] * np.clip(keep, .25, 1)).astype(np.uint8)
        b = [int((e['x'] - 60) * K), int((e['y'] - 40) * K), int((e['x'] + 60) * K), int((e['y'] + 40) * K)] if name == 'mouse' else [int((e['x'] - 110) * K), int((e['y'] - 40) * K), int((e['x'] + 110) * K), int((e['y'] + 60) * K)]
        im = Image.fromarray(a).crop(b); im.resize((im.width * 2 // 3, im.height * 2 // 3), Image.LANCZOS).save(f'{out}/{name}-{look}-{unit}.png')
print(name, look, 'ok')
