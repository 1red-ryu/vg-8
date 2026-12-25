# blender -b --factory-startup -P scene.py -- <view> <w0|w1|w2|w3> <out folder> <samples> <scale> <passes: up,down,glow,dial>
# The VG-8 from straight above, 100 pixels of the editor = 1 unit, so that every picture fits the layout exactly.
import bpy, sys, os, math
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, here)
from layout import *
name, look, out, samples, scale, passes = sys.argv[sys.argv.index('--') + 1:]
samples = int(samples); scale = float(scale); passes = passes.split(','); T = AGE[look]; L = view(name if name != 'module' else 'blank'); os.makedirs(out, exist_ok=True)
U = .01; D = bpy.data
for o in list(D.objects): D.objects.remove(o)
sc = bpy.context.scene; PW, PH = (640, 900) if name == 'module' else (W, H)

# ---- materials: everything takes its print and its wear from the same two pictures, seen from above
def img(kind, colour): i = D.images.load(f'{here}/tex/{name}-{look}-{kind}.png'); i.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'; return i
INK, WEAR = img('ink', True), img('wear', False)
def mat(nm, col, rough, metal=0., bump=.0, grain=900., wear=1., ink=True, spec=.5, coat=0.):
    m = D.materials.new(nm); m.use_nodes = True; t = m.node_tree; N = t.nodes; k = t.links.new; b = next(n for n in N if n.type == 'BSDF_PRINCIPLED')
    def n(kind, **kw):
        x = N.new(kind)
        for a, v in kw.items(): setattr(x, a, v)
        return x
    def mix(f, a, c, rgb=True):
        x = n('ShaderNodeMix', data_type='RGBA' if rgb else 'FLOAT'); s = [i for i in x.inputs if i.enabled]; o = next(o for o in x.outputs if o.enabled)
        for i, v in zip(s, (f, a, c)):
            if hasattr(v, 'links'): k(v, i)
            else: i.default_value = v
        return o
    def math_(op, a, c):
        x = n('ShaderNodeMath', operation=op)
        for i, v in zip(x.inputs, (a, c)):
            if hasattr(v, 'links'): k(v, i)
            else: i.default_value = v
        return x.outputs[0]
    g = n('ShaderNodeNewGeometry'); mp = n('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / (PW * U), 1 / (PH * U), 1); mp.inputs['Location'].default_value = (0, 1, 0); k(g.outputs['Position'], mp.inputs['Vector'])
    wi = n('ShaderNodeTexImage', image=WEAR); k(mp.outputs[0], wi.inputs[0]); sep = n('ShaderNodeSeparateColor'); k(wi.outputs[0], sep.inputs[0]); fine, deep, dirt = (math_('MULTIPLY', sep.outputs[i], wear) for i in range(3))
    big = n('ShaderNodeTexNoise'); big.inputs['Scale'].default_value = 1.3; big.inputs['Detail'].default_value = 5; k(g.outputs['Position'], big.inputs['Vector'])
    c = mix(math_('MULTIPLY', big.outputs[0], .5), (*col, 1), (*[v * 1.7 for v in col], 1))
    c = mix(math_('MULTIPLY', dirt, .16), c, (.17, .145, .115, 1)); c = mix(math_('MULTIPLY', fine, .75), c, (.060, .061, .064, 1))
    r = math_('ADD', rough, math_('MULTIPLY', math_('SUBTRACT', big.outputs[0], .5), .16)); r = math_('ADD', r, math_('MULTIPLY', dirt, .2))
    me = metal
    if ink: ii = n('ShaderNodeTexImage', image=INK); k(mp.outputs[0], ii.inputs[0]); c = mix(ii.outputs[1], c, ii.outputs[0]); r = mix(ii.outputs[1], r, .5, False)
    c = mix(deep, c, (.165, .165, .170, 1)); r = mix(deep, r, .36, False); me = mix(deep, mix(math_('MULTIPLY', fine, .5), metal, 1., False), 1., False)
    k(c, b.inputs['Base Color']); k(r, b.inputs['Roughness']); k(me, b.inputs['Metallic']); b.inputs['Specular IOR Level'].default_value = spec; b.inputs['Coat Weight'].default_value = coat; b.inputs['Coat Roughness'].default_value = .08
    nz = n('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = grain / 10; nz.inputs['Detail'].default_value = 3; nz.inputs['Roughness'].default_value = .6; k(g.outputs['Position'], nz.inputs['Vector'])
    h = math_('SUBTRACT', math_('MULTIPLY', nz.outputs[0], bump), math_('ADD', math_('MULTIPLY', fine, .25), math_('MULTIPLY', deep, .8)))
    bu = n('ShaderNodeBump'); bu.inputs['Strength'].default_value = .55; bu.inputs['Distance'].default_value = .012; k(h, bu.inputs['Height'])
    be = n('ShaderNodeBevel', samples=4); be.inputs['Radius'].default_value = .012; k(be.outputs[0], bu.inputs['Normal']); k(bu.outputs[0], b.inputs['Normal'])
    if wear > .3:      # paint gone from the edges: where the rounded normal differs from the flat one
        dt = n('ShaderNodeVectorMath', operation='DOT_PRODUCT'); k(be.outputs[0], dt.inputs[0]); k(g.outputs['True Normal'], dt.inputs[1])
        en = n('ShaderNodeTexNoise'); en.inputs['Scale'].default_value = 7; en.inputs['Detail'].default_value = 8; k(g.outputs['Position'], en.inputs['Vector'])
        e = math_('MULTIPLY', math_('SUBTRACT', math_('ADD', math_('MULTIPLY', math_('SUBTRACT', 1., dt.outputs['Value']), 3.), en.outputs[0]), .95 - .22 * T), 6.)
        cl = n('ShaderNodeClamp'); k(e, cl.inputs[0]); e = math_('MULTIPLY', cl.outputs[0], wear)
        k(mix(e, c, (.17, .17, .175, 1)), b.inputs['Base Color']); k(mix(e, me, 1., False), b.inputs['Metallic']); k(mix(e, r, .36, False), b.inputs['Roughness'])
    return m
CASE = mat('case', (.0085, .0085, .0095), .46, bump=1.0, grain=520)
STRIP = mat('strip', (.016, .016, .018), .50, bump=.8, grain=520)
KEY = mat('key', (.012, .012, .013), .40, bump=.25, grain=1100, wear=.35)
RUB = mat('rubber', (.015, .015, .016), .62, bump=.9, grain=420, wear=.5)
CAP = mat('cap', (.017, .017, .019), .44, bump=.35, grain=800, wear=.75)
WELL = mat('well', (.004, .004, .004), .7, wear=.0, ink=False)
KNOB = mat('knob', (.012, .012, .013), .33, bump=.12, grain=1100, wear=.22, ink=False)
GLASS = mat('glass', (.0025, .0025, .003), .07, wear=.10, ink=False, spec=.6)
SIDE = mat('side', (.020, .020, .022), .27, bump=.10, grain=700, wear=.8, ink=False)
STEEL = mat('steel', (.55, .54, .52), .30, metal=1., wear=.8, ink=False)
FLOOR = mat('floor', (.010, .009, .009), .85, bump=2., grain=160, wear=0., ink=False)
def flat(nm, col, rough=.4, emit=None, power=0.):
    m = D.materials.new(nm); m.use_nodes = True; b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'); b.inputs['Base Color'].default_value = (*col, 1); b.inputs['Roughness'].default_value = rough
    if emit: b.inputs['Emission Color'].default_value = (*emit, 1); b.inputs['Emission Strength'].default_value = power
    return m
LED = flat('led', (.10, .004, .003), .18); LCDOFF = flat('lcdoff', (.035, .040, .022), .35)

# ---- meshes
def mesh(nm, v, f, m, bevel=0., seg=3, smooth=False):
    me = D.meshes.new(nm); me.from_pydata(v, [], f); me.validate(); me.update(); o = D.objects.new(nm, me); sc.collection.objects.link(o); me.materials.append(m)
    if smooth: me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
    if bevel: b = o.modifiers.new('b', 'BEVEL'); b.width = bevel; b.segments = seg; b.limit_method = 'ANGLE'; b.angle_limit = math.radians(30); b.harden_normals = False
    return o
def prism(nm, bottom, top, z0, z1, m, bevel=0., seg=3):     # corner lists in pixels, y down; z1 may be a list
    n = len(bottom); zz = z1 if isinstance(z1, (list, tuple)) else [z1] * n
    v = [(x * U, -y * U, z0) for x, y in bottom] + [(x * U, -y * U, z) for (x, y), z in zip(top, zz)]
    f = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))] + [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)]
    return mesh(nm, v, f, m, bevel, seg)
rect = lambda x, y, w, h, i=0.: [(x + i, y + i), (x + w - i, y + i), (x + w - i, y + h - i), (x + i, y + h - i)]
def lathe(nm, x, y, prof, m, n=96, z=0.):
    v, f = [], []
    for r, h in prof: v += [(x * U + r * U * math.cos(2 * math.pi * i / n), -y * U + r * U * math.sin(2 * math.pi * i / n), z + h) for i in range(n)]
    for j in range(len(prof) - 1): f += [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for i in range(n)]
    f.append(tuple(range((len(prof) - 1) * n, len(prof) * n))); o = mesh(nm, v, f, m, smooth=True); return o
def cut(o, boxes, depth):
    v, f = [], []
    for x, y, w, h in boxes:
        k = len(v); v += [(a * U, -b * U, z) for z in (-depth, 1.) for a, b in rect(x, y, w, h)]; f += [tuple(k + i for i in q) for q in ((0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0))]
    me = D.meshes.new('cut'); me.from_pydata(v, [], f); me.update(); c = D.objects.new('cut', me); sc.collection.objects.link(c); c.hide_render = True; me.materials.append(WELL)
    import bmesh; bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    b = o.modifiers.new('cut', 'BOOLEAN'); b.object = c; b.operation = 'DIFFERENCE'; b.solver = 'EXACT'
    o.modifiers.move(len(o.modifiers) - 1, 0)

moving = []     # (object, how far down)
mesh('floor', [(-3, 3, -1.3), (15, 3, -1.3), (15, -11, -1.3), (-3, -11, -1.3)], [(0, 3, 2, 1)], FLOOR)
if name == 'module':    # a plain box for the module plugins: 640 x 900, its middle can be left out
    plate = prism('plate', [(1, 1), (639, 1), (639, 899), (1, 899)], [(5, 5), (635, 5), (635, 895), (5, 895)], -1.2, 0, CASE, .03, 4)
    L['screws'] = [(x, y, 4.6, 0) for x in (11.5, 628.5) for y in (11.5, 888.5)]
else:
    top = [(62, 5), (1138, 5), (1190, 650), (10, 650)]; foot = [(44, 1), (1156, 1), (1199, 654), (1, 654)]
    plate = prism('plate', foot, top, -.42, 0, CASE, .035, 4)
    strip = prism('strip', [(1, 656), (1199, 656), (1199, 775), (1, 775)], [(4, 659), (1196, 659), (1196, 772), (4, 772)], -.6, -.05, STRIP, .025, 3)
    isup = lambda r: r[1] < 655
    pad = lambda r, a: (r[0] - a, r[1] - a, r[2] + 2 * a, r[3] + 2 * a)
    holes = [pad(k[:4], 1.4) for k in L['keys']] + L['slots']
    cut(plate, [r for r in holes if isup(r)] + L['glass'] + [pad(p, 2.) for p in L['pedals']], .09); cut(strip, [r for r in holes if not isup(r)], .16)
    for r in L['glass']: prism('glass', rect(*r, .3), rect(*r, .3), -.09, -.03, GLASS)
    for r in L['slots']: z = -.075 if isup(r) else -.14; prism('slot', rect(*r, .3), rect(*r, .3), z - .02, z, WELL)
    if L['lcd']: x, y, w, h = L['lcd']; prism('lcdframe', rect(x - 6, y - 5, w + 12, h + 10), rect(x - 6, y - 5, w + 12, h + 10), -.04, -.027, flat('mask', (.002, .002, .002), .5)); lcd = prism('lcd', rect(x, y, w, h), rect(x, y, w, h), -.04, -.024, LCDOFF)
    for k in L['keys']:
        z = 0 if isup(k) else -.05; small = k[2] < 50 and isup(k)
        moving.append((prism('key', rect(*k[:4], .4), rect(*k[:4], 2.2 if small else 1.8), z - .15, z + .085, KEY, .022, 4), .075))
    for x, y in L['leds']: lathe('ledring', x, y, [(5.6, 0), (5.6, .012), (4.4, .012), (4.2, -.01)], WELL); lathe('led', x, y, [(4.2, 0), (4.1, .02), (3.3, .045), (2, .06), (.6, .066)], LED, 32)
    for x, y, w, h in L['pedals']:
        r = lambda a, b, c, e: [(x + a, y + b), (x + c, y + b), (x + c, y + e), (x + a, y + e)]
        prism('foot', rect(x, y, w, h), rect(x, y, w, h, 1), -.08, .02, RUB, .01, 2)
        prism('house', rect(x, y, w, h, 2), r(21, 8, 75, 178), .02, .24, SIDE, .012, 3)
        prism('well', r(21, 62, 75, 183), r(21, 62, 75, 183), .02, .243, WELL)
        cap = [(x + 2, y + 5), (x + 94, y + 5), (x + 74, y + 64), (x + 22, y + 64)]; ct = [(x + 7, y + 13), (x + 89, y + 13), (x + 71.5, y + 61), (x + 24.5, y + 61)]
        moving.append((prism('cap', cap, ct, .06, [.40, .40, .47, .47], CAP, .028, 4), .10))
        moving.append((prism('tread', r(23, 65, 73, 181), r(26, 67, 70, 177), .09, [.46, .46, .34, .34], RUB, .03, 4), .13))
        for sx in (x + 11.5, x + 84.5): L['screws'].append((sx, y + 60, 6., .10))
    for x, y, r in L['knobs']:
        z = 0 if y < 655 else -.05
        lathe('skirt', x, y, [(r + 2.2, 0), (r + 2, .03), (r, .06), (r - .5, .07)], KNOB, z=z)
        n, tr = 120, []; fl = lambda a: r * .86 + (.35 if a % 4 < 2 else -.35)
        pr = [(None, .05), (None, .34), (r * .80, .385), (r * .74, .392), (r * .2, .384)]; v, f = [], []
        for q, h in pr: v += [((x + (q or fl(i)) * math.cos(2 * math.pi * i / n)) * U, (-y + (q or fl(i)) * math.sin(2 * math.pi * i / n)) * U, z + h) for i in range(n)]
        for j in range(4): f += [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for i in range(n)]
        f.append(tuple(range(4 * n, 5 * n))); mesh('knob', v, f, KNOB)
dial = None
if L['dial']:
    x, y, r = L['dial']; lathe('dialwell', x, y, [(r + 3, .002), (r + 3, .004), (1, .004)], WELL)
    # a height field for the top: rounded rim, slightly hollow, with the finger dimple
    n, R = 128, 72; v, f = [], []; dc, dr = .56, .35
    def hz(q, a):
        h = .30 - .02 * (1 - q * q) if q < .93 else .30 - .16 * (1 - math.sqrt(max(0, 1 - ((q - .93) / .07) ** 2)))
        e = math.hypot(q * math.cos(a) - dc, q * math.sin(a)) / dr
        if e < 1: h -= .15 * math.sqrt(1 - e * e) ** 1.0 * (1 - math.exp(-(1 - e) * 14))
        return h
    v.append((0, 0, hz(0, 0)))
    for j in range(1, R + 1): v += [(j / R * r * U * math.cos(2 * math.pi * i / n), j / R * r * U * math.sin(2 * math.pi * i / n), hz(j / R, 2 * math.pi * i / n)) for i in range(n)]
    v += [(r * U * math.cos(2 * math.pi * i / n), r * U * math.sin(2 * math.pi * i / n), 0) for i in range(n)]
    f += [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
    for j in range(R): f += [(1 + j * n + i, 1 + (j + 1) * n + i, 1 + (j + 1) * n + (i + 1) % n, 1 + j * n + (i + 1) % n) for i in range(n)]
    dial = mesh('dial', v, f, KNOB, smooth=True); dial.location = (x * U, -y * U, .0)
for s in L['screws']:
    x, y, r, z = (*s, 6.5, .0)[:4] if len(s) == 2 else s
    if len(s) == 2: z = 0 if name == 'module' else -.05
    lathe('screw', x, y, [(r, 0), (r * .97, .025), (r * .75, .05), (r * .3, .058)], STEEL, 40, z)
    a = (x * 7 + y * 3) % 1.5
    for q in (a, a + math.pi / 2):
        c, s_ = math.cos(q), math.sin(q); P = [(x + u * c - w * s_, y + u * s_ + w * c) for u, w in ((-r * .55, -r * .13), (r * .55, -r * .13), (r * .55, r * .13), (-r * .55, r * .13))]
        prism('slit', P, P, z + .03, z + .0605, WELL)

# ---- signed with a silver paint marker: metal paint that lies on the grain of the case, runs thin in the fast strokes, and wears off
if name in SIGN:
    x, y, w, deg = SIGN[name]; h = w * 700 / 1800; m = D.materials.new('sign'); m.use_nodes = True; N = m.node_tree.nodes; k = m.node_tree.links.new; b = next(n for n in N if n.type == 'BSDF_PRINCIPLED')
    def mt(op, a, c, clamp=True):
        q = N.new('ShaderNodeMath'); q.operation = op; q.use_clamp = clamp
        for s_, v in zip(q.inputs, (a, c)):
            if hasattr(v, 'links'): k(v, s_)
            else: s_.default_value = v
        return q.outputs[0]
    def noise(scale, detail): q = N.new('ShaderNodeTexNoise'); q.inputs['Scale'].default_value = scale; q.inputs['Detail'].default_value = detail; k(g.outputs['Position'], q.inputs['Vector']); return q
    im_ = D.images.load(f'{here}/tex/sign.png'); im_.colorspace_settings.name = 'Non-Color'; im_.alpha_mode = 'CHANNEL_PACKED'; a_ = N.new('ShaderNodeTexImage'); a_.image = im_; a_.extension = 'CLIP'; uv = N.new('ShaderNodeUVMap'); k(uv.outputs[0], a_.inputs[0]); ch = N.new('ShaderNodeSeparateColor'); k(a_.outputs[0], ch.inputs[0])
    g = N.new('ShaderNodeNewGeometry'); mp = N.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / (PW * U), 1 / (PH * U), 1); mp.inputs['Location'].default_value = (0, 1, 0); k(g.outputs['Position'], mp.inputs['Vector'])
    wi = N.new('ShaderNodeTexImage'); wi.image = WEAR; k(mp.outputs[0], wi.inputs[0]); sep = N.new('ShaderNodeSeparateColor'); k(wi.outputs[0], sep.inputs[0])
    leather = noise(52, 3); leather.inputs['Roughness'].default_value = .6; patch = noise(2.6, 6)
    c = N.new('ShaderNodeCombineColor'); v = mt('ADD', mt('ADD', .50, mt('MULTIPLY', ch.outputs[1], .30)), mt('MULTIPLY', mt('SUBTRACT', noise(240, 1).outputs[0], .5, False), 1.2, False)); [k(v, i) for i in c.inputs[:3]]; k(c.outputs[0], b.inputs['Base Color']); b.inputs['Metallic'].default_value = .90; b.inputs['Roughness'].default_value = .25
    # thin paint misses the bottom of the grain; the years rub it off the tops, in patches
    miss = mt('MULTIPLY', mt('SUBTRACT', .47, leather.outputs[0]), mt('MULTIPLY', mt('SUBTRACT', 1., ch.outputs[0]), 9.)); rub = mt('MULTIPLY', mt('SUBTRACT', mt('ADD', leather.outputs[0], mt('MULTIPLY', patch.outputs[0], .9), False), 1.13 - .16 * T), 7.)
    al = mt('MULTIPLY', a_.outputs[1], mt('SUBTRACT', 1., mt('ADD', mt('ADD', miss, mt('MULTIPLY', rub, .75 * T)), mt('ADD', sep.outputs[1], mt('MULTIPLY', sep.outputs[0], .5))))); k(al, b.inputs['Alpha'])
    bu = N.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = 1.; bu.inputs['Distance'].default_value = .012; k(mt('ADD', mt('MULTIPLY', leather.outputs[0], .22, False), mt('MULTIPLY', ch.outputs[2], 0.55 * w / 208, False), False), bu.inputs['Height']); k(bu.outputs[0], b.inputs['Normal'])
    ca, sa = math.cos(math.radians(deg)), math.sin(math.radians(deg)); uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
    o = mesh('sign', [((x + (u_ - .5) * w * ca - (v_ - .5) * h * sa) * U, (-y + (u_ - .5) * w * sa + (v_ - .5) * h * ca) * U, .003) for u_, v_ in uvs], [(0, 1, 2, 3)], m, smooth=False); o.visible_shadow = False
    ul = o.data.uv_layers.new(name='UVMap')
    for lp in o.data.loops: ul.data[lp.index].uv = uvs[lp.vertex_index]
# ---- light: a large softbox at the back left, a cooler edge from the right, a little of the room
def area(x, y, z, sx, sy, power, col, aim=(6, -3.4, 0)):
    l = D.lights.new('a', 'AREA'); l.shape = 'RECTANGLE'; l.size = sx; l.size_y = sy; l.energy = power; l.color = col; o = D.objects.new('a', l); sc.collection.objects.link(o); o.location = (x, y, z)
    from mathutils import Vector; o.rotation_euler = (Vector(aim) - o.location).to_track_quat('-Z', 'Y').to_euler(); return o
lights = [area(1.5, 5.5, 6.5, 9, 3, 900, (1., .93, .84)), area(14.5, -1, 4, 1.4, 7, 260, (.72, .84, 1.)), area(-3, -6, 5, 4, 4, 120, (1., .86, .72)), area(3.4, -1.2, 12, 5.5, 1.6, 300, (1, .97, .92), (4.6, -2.6, 0))]
# the glass would show that lamp as a white patch
lk = D.collections.new('not on glass'); lights[3].light_linking.receiver_collection = lk
for o in sc.objects:
    if o.name.split('.')[0] in ('glass', 'lcd', 'lcdframe'): lk.objects.link(o)
for c in lk.collection_objects: c.light_linking.link_state = 'EXCLUDE'
wo = D.worlds.new('w'); sc.world = wo; wo.use_nodes = True; bg = next(n for n in wo.node_tree.nodes if n.type == 'BACKGROUND'); bg.inputs[0].default_value = (.5, .55, .62, 1); bg.inputs[1].default_value = .16

cam = D.cameras.new('c'); cam.type = 'ORTHO'; co = D.objects.new('c', cam); sc.collection.objects.link(co); sc.camera = co
ww, hh = (640, 900) if name == 'module' else (W, H); cam.ortho_scale = max(ww, hh) * U; cam.sensor_fit = 'AUTO'; co.location = (ww * U / 2, -hh * U / 2, 20); cam.clip_end = 60
r = sc.render; r.engine = 'CYCLES'; r.resolution_x = round(ww * scale); r.resolution_y = round(hh * scale); r.resolution_percentage = 100; r.image_settings.file_format = 'PNG'; r.image_settings.color_depth = '16'
cy = sc.cycles; cy.samples = samples; cy.use_denoising = True; cy.denoiser = 'OPENIMAGEDENOISE'; cy.device = 'GPU'; cy.max_bounces = 5
p = bpy.context.preferences.addons['cycles'].preferences; p.compute_device_type = 'OPTIX'; p.get_devices()
for d in p.devices: d.use = d.type == 'OPTIX'
sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'; sc.view_settings.exposure = .75
def render(tag): r.filepath = f'{out}/{name}-{look}-{tag}.png'; bpy.ops.render.render(write_still=True); print('DONE', tag, flush=True)
def crop(x, y, w, h):
    r.use_border = r.use_crop_to_border = True; r.border_min_x = x / ww; r.border_max_x = (x + w) / ww; r.border_min_y = 1 - (y + h) / hh; r.border_max_y = 1 - y / hh
if 'up' in passes: render('up')
if 'down' in passes:
    for o, d in moving: o.location.z -= d
    render('down')
    for o, d in moving: o.location.z += d
if 'dial' in passes and dial:
    x, y, q = L['dial']; crop(x - 56, y - 56, 112, 112)
    for i in range(48): dial.rotation_euler.z = math.pi / 2 - 2 * math.pi * i / 48; render('dial%02d' % i)
    r.use_border = r.use_crop_to_border = False
if 'glow' in passes and L['lcd']:       # only the light of the display on the case
    for l in lights: l.hide_render = True
    bg.inputs[1].default_value = 0; sc.view_settings.view_transform = 'Standard'; sc.view_settings.look = 'None'; sc.view_settings.exposure = 0
    lcd.data.materials[0] = flat('on', (0, 0, 0), .5, (.86, .95, .03), 26.)
    x, y, w, h = L['digits']; prism('dig', rect(x, y, w, h, 12), rect(x, y, w, h, 12), -.03, -.02, flat('red', (0, 0, 0), .5, (1., .03, .01), 9.))
    for o in (lcd,): o.location.z += .10
    render('glow')
