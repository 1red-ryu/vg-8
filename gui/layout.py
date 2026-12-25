# Where everything is, in the pixels of the editor (1200 x 776). Used by the textures, by the Blender scene, and checked against PluginEditor.cpp.
W, H = 1200, 776
AGE = dict(w0=.12, w1=.38, w2=.68, w3=1.)     # the stages of wear
FX = [410 + round(45.6 * i) for i in range(6)]
PEDAL = [155, 333, 510, 689, 865, 1044]
# the signature: middle, width, angle. Only on the copy of the real unit, not on the modern faces
SIGN = dict(classic=(174, 264, 208, 3.))
JACKS = [('POWER', 262), ('MEMORY CARD', 420), ('MIDI IN', 560), ('MIDI OUT', 630), ('EXP PEDAL', 708), ('EXT SWITCH', 782), ('PHONES', 846), ('MIX OUT', 904), ('GK IN', 962), ('GUITAR OUT', 1022)]

def view(name):
    """boxes: keys = pushed caps, slots = shallow recesses, glass = display windows, knobs, leds; ink = print"""
    L = dict(keys=[], slots=[], glass=[], lcd=None, digits=None, knobs=[], dial=None, leds=[], pedals=[], screws=[], ink=[])
    t = lambda s, x, y, h, col='w', bold=True, align='c', stretch=1.16, box=None: L['ink'].append(dict(kind='text', s=s, x=x, y=y, h=h, col=col, bold=bold, align=align, stretch=stretch, box=box))
    ln = lambda x0, y0, x1, y1, w=1.2, col='w': L['ink'].append(dict(kind='line', p=(x0, y0, x1, y1), w=w, col=col))
    tri = lambda x, y, r, deg, col='w': L['ink'].append(dict(kind='tri', x=x, y=y, r=r, deg=deg, col=col))
    dot = lambda x, y, r, col='w': L['ink'].append(dict(kind='dot', x=x, y=y, r=r, col=col))
    if name in ('classic', 'mouse', 'pedals'):
        for s, x in JACKS: t(s, x, 20, 9)
        ln(536, 28, 654, 28, 1)
    if name == 'classic':
        L['glass'].append((150, 62, 550, 160)); L['lcd'] = (366, 78, 320, 128); L['digits'] = (166, 92, 130, 96)
        for x, y in [(800, 92), (800, 188), (752, 140), (848, 140), (340, 276), (280, 332), (208, 332)] + [(FX[i], 276 if i % 2 else 332) for i in range(6)] + \
                    [(768, 276), (824, 276), (880, 276), (740, 332), (796, 332), (852, 332), (908, 332)]: L['keys'].append((x - 17, y - 14, 34, 28, None))
        for i in range(6):
            y0 = 228 if i % 2 else 234
            dot(FX[i], y0, 2.6); ln(FX[i], y0, FX[i], 260 if i % 2 else 316, 1.2); t('F%d' % (i + 1), FX[i], 300 if i % 2 else 356, 11)
        L['leds'] += [(320, 250), (730, 250)]
        t('PAGE', 346, 250, 11); t('SYSTEM', 280, 308, 11); t('PLAY', 208, 308, 12, 'o')
        for s, x, w in (('COMPARE', 768, 62), ('COPY', 824, 42), ('WRITE', 880, 46)): t(s, x, 250, 10, 'k', box=(x - w / 2, 243, w, 14))
        for s, x in (('COMMON', 740), ('INST', 796), ('EFFECT', 852), ('EQ/VOL', 908)): t(s, x, 308, 10.5)
        ln(716, 360, 776, 360); ln(872, 360, 932, 360); t('PATCH EDIT', 824, 360, 11)
        t('CURSOR', 800, 62, 11); t('VALUE', 966, 76, 11); t('VOLUME', 1074, 108, 11); t('MIN', 1050, 176, 9.5); t('MAX', 1098, 176, 9.5)
        for i, d in enumerate(((0, -13), (13, 0), (0, 13), (-13, 0))): tri(800 + d[0], 140 + d[1], 4.5, i * 90)
        L['dial'] = (966, 144, 50); L['knobs'].append((1074, 144, 19))
        L['slots'] += [(972, 322, 136, 24), (972, 350, 136, 24)]
        L['ink'].append(dict(kind='emblem', x=1036, y=262, w=172))
    if name in ('mouse', 'pedals'):       # 'pedals': the mouse view with the pedals in place of the list
        L['glass'].append((112, 36, 880, 268)); L['lcd'] = (344, 42, 640, 256); L['digits'] = (124, 62, 158, 112)
        x = 112
        for s, gap in (('PLAY', 0), ('INST', 0), ('EFFECT', 0), ('EQ/VOL', 0), ('COMMON', 0), ('PAGE', 0), ('SYSTEM', 18), ('COMPARE', 18), ('COPY', 0), ('WRITE', 0)):
            x += gap; L['keys'].append((x, 318, 80, 30, s)); x += 85
        t('VOLUME', 1059, 62, 11); t('MIN', 1026, 130, 9); t('MAX', 1092, 130, 9)
        L['knobs'].append((1059, 103, 25))
        L['slots'] += [(1000, 208, 118, 26), (1000, 242, 118, 26), (84, 368, 170, 26), (266, 368, 338, 26)]
        if name == 'mouse': L['slots'].append((620, 368, 496, 26)); L['glass'].append((78, 398, 1044, 244))
        L['ink'].append(dict(kind='emblem', x=1056, y=178, w=100))
    if name in ('classic', 'pedals'):
        yl = 393 if name == 'classic' else 616
        for i, x in enumerate(PEDAL): L['pedals'].append((x - 48, 408, 96, 186))
        for i, s in enumerate(('MOD', 'DELAY', 'REVERB', 'TUNER', 'GROUP', 'GROUP')):
            t(s, PEDAL[i] - (9 if i > 3 else 0), yl, 14, stretch=1.22)
        tri(PEDAL[4] + 31, yl, 5.5, 180); tri(PEDAL[5] + 31, yl, 5.5, 0)
        t('S1', 1121, yl, 10.5, 'k', box=(1108, yl - 7, 26, 14))
        for i in range(4): t(str(i + 1), PEDAL[i], 440, 31, stretch=1.2)
        for i in (4, 5): t('BANK', PEDAL[i], 429, 14, stretch=1.2); tri(PEDAL[i], 450, 8, 180 if i == 4 else 0)
    if name in ('classic', 'mouse', 'pedals'):    # the strip
        for s, x in (('GK-2A', 454), ('EXP PEDAL', 738), ('EXT SW', 900), ('MEMORY CARD', 990)): t(s, x, 672, 10.5, 'o', align='l', stretch=1.08)
        for x in (442, 724, 892, 984, 1097): ln(x, 676, x, 760, 1, 'd')
        t('TRIM', 232, 703, 9.5); t('VOL', 490, 703, 9.5)
        for i in range(6): L['slots'].append((276 + 26 * i, 700, 18, 46)); t(str(6 - i), 285 + 26 * i, 754, 9.5)
        L['slots'] += [(24, 692, 180, 26), (24, 726, 180, 26), (530, 690, 176, 26), (820, 726, 64, 26), (738, 690, 70, 62), (996, 712, 92, 40)]
        L['knobs'] += [(232, 732, 18), (490, 732, 18)]
        L['keys'] += [(560, 726, 66, 26, 'DOWN/S1'), (632, 726, 60, 26, 'UP/S2'), (900, 726, 34, 26, '1'), (938, 726, 34, 26, '2'), (1106, 712, 70, 40, 'FILES')]
        L['screws'] += [(12, 664), (1188, 664), (12, 766), (1188, 766)]
    for k in L['keys']:
        if k[4]: t(k[4], k[0] + k[2] / 2, k[1] + k[3] / 2, 10 if len(k[4]) > 6 else 11, stretch=1.05)
    return L
