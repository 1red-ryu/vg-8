# post.py <folder with the renders> <folder for the plugin> : bloom of the display into an overlay, JPEG for the cases, strips for the dial
import sys, os, glob
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
src, dst = sys.argv[1:3]; todo = sys.argv[3:] or ['classic', 'mouse', 'pedals', 'module']; os.makedirs(dst, exist_ok=True); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout import *
rd = lambda p: np.asarray(Image.open(p).convert('RGB'), np.float32) / 255
lum = lambda a: a @ np.array([.3, .59, .11], np.float32)
def bloom(a, k, s):     # light spreading in the film: wide and warm
    hot = np.clip(a - .42, 0, 1); return np.clip(a + sum(np.stack([gaussian_filter(hot[..., c], r * s) for c in range(3)], 2) * np.array(t) for r, t in ((3, (.30, .22, .16)), (14, (.34, .18, .10)))) * k, 0, 1)
for v in todo:
    for l in AGE:
        p = f'{src}/{v}-{l}-'
        if not os.path.exists(p + 'up.png'): continue
        up = rd(p + 'up.png') * (.74 if v == 'module' else 1); s = up.shape[1] / (640 if v == 'module' else W); L = view(v if v != 'module' else 'blank'); k = .8
        save = lambda a, n, q=88: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(f'{dst}/{v}-{l}-{n}.jpg', quality=q, subsampling=0, optimize=True)
        u_ = bloom(up, k, s); only = np.ones(up.shape[:2], bool)
        if v == 'pedals': only[:] = False; only[int(362 * s):int(654 * s)] = True     # the rest is the same as in 'mouse'
        u_[~only] = 0; save(u_, 'up')
        if os.path.exists(p + 'down.png'):
            d = bloom(rd(p + 'down.png'), k, s); m = np.zeros(d.shape[:2], bool)      # only what moves is needed
            for r in [q[:4] for q in L['keys']] + L['pedals']: x, y, w, h = r; m[int((y - 6) * s):int((y + h + 6) * s), int((x - 6) * s):int((x + w + 6) * s)] = True
            d[~(m & only)] = 0; save(d, 'down')
        if os.path.exists(p + 'glow.png'):
            g = rd(p + 'glow.png'); H_, W_ = g.shape[:2]; sm = lambda a, r: np.stack([gaussian_filter(a[..., c], r * s) for c in range(3)], 2)
            src_ = np.zeros_like(g); hole = np.zeros((H_, W_), bool)
            for (x, y, w, h), col in ((L['lcd'], (.90, .96, .04)), ((L['digits'][0] + 12, L['digits'][1] + 12, L['digits'][2] - 24, L['digits'][3] - 24), (1., .06, .02))):
                q = np.s_[int(y * s):int((y + h) * s), int(x * s):int((x + w) * s)]; src_[q] = col; hole[int((y - 3) * s):int((y + h + 3) * s), int((x - 3) * s):int((x + w + 3) * s)] = True
            spill = np.where(hole[..., None], 0, g); spill = np.maximum(spill, 0) * (.55 if v == 'classic' else .35)
            r = L['digits']; src_[int(r[1] * s):int((r[1] + r[3]) * s), int(r[0] * s):int((r[0] + r[2]) * s)] *= .30
            t = spill + sm(src_, 6) * .28 + sm(src_, 22) * .13 + sm(src_, 90) * (.13 if v == 'classic' else .08); t = 1 - np.exp(-t * 1.0)
            a = t.max(2); rgb = t / np.maximum(a, 1e-4)[..., None]; im = Image.fromarray((np.dstack([rgb, a]) * 255 + .5).astype(np.uint8), 'RGBA'); im.resize((W_ // 2, H_ // 2), Image.LANCZOS).save(f'{dst}/{v}-glow.png', optimize=True)
        ds = sorted(glob.glob(p + 'dial??.png'))
        if ds: f = [bloom(rd(q), k, s) for q in ds]; n = 8; Image.fromarray((np.clip(np.vstack([np.hstack(f[i:i + n]) for i in range(0, len(f), n)]), 0, 1) * 255 + .5).astype(np.uint8)).save(f'{dst}/{v}-dial.jpg', quality=91, subsampling=0, optimize=True)
        for u in ('vg8', 'ex'):
            q = f'{os.path.dirname(os.path.abspath(__file__))}/tex/{v}-{l}-{u}.png'
            if l == 'w1' and v != 'pedals' and os.path.exists(q): Image.open(q).save(f'{dst}/{v}-{u}.png', optimize=True)
