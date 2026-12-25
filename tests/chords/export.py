# Writes core/notenet_data.h from the model file of the basic-pitch package (Spotify, Apache 2.0)
import os, sys, numpy as np, onnx
from onnx import numpy_helper as h
import basic_pitch
g = onnx.load(os.path.dirname(basic_pitch.__file__) + '/saved_models/icassp_2022/nmp.onnx').graph
I = {i.name: h.to_array(i) for i in g.initializer}; C = [n for n in g.node if n.op_type == 'Conv']
def conv(*shape):
    n, = {(n.input[1], n.input[2] if len(n.input) > 2 else '') for n in C if I[n.input[1]].shape == shape}; return I[n[0]], I[n[1]]
A = {}
k = [I[w] for w in dict.fromkeys(n.input[1] for n in C if I[n.input[1]].shape == (36, 1, 1, 256))]
A['kWaveA'], A['kWaveB'] = k[0].reshape(36, 256), k[1].reshape(36, 256)
A['kHalf'] = [I[n.input[1]] for n in C if I[n.input[1]].shape == (1, 1, 1, 256)][0].ravel()
A['kLength'] = [v for v in I.values() if v.shape == (309, 1, 1)][0].ravel()
A['kC1'], A['kC1b'] = conv(8, 8, 3, 39)
A['kC2'], A['kC2b'] = conv(1, 8, 5, 5)
# channels last, so that all 32 are done at once
w, b = conv(32, 8, 5, 5); A['kO1'], A['kO1b'] = w.transpose(1, 2, 3, 0), b
w, b = conv(32, 1, 7, 7); A['kN1'], A['kN1b'] = w[:, 0].transpose(1, 2, 0), b
w, b = conv(1, 32, 7, 3); A['kN2'], A['kN2b'] = w[0].transpose(1, 2, 0), b
w, b = conv(1, 33, 3, 3); A['kO2n'], A['kO2'], A['kO2b'] = w[0, 0], w[0, 1:].transpose(1, 2, 0), b
with open(sys.argv[1], 'w', newline='\n') as f:
    f.write('// Made by tests/chords/export.py: the numbers of the basic-pitch note model (icassp_2022).\n// Copyright 2022 Spotify AB, Apache License 2.0, https://www.apache.org/licenses/LICENSE-2.0\n#pragma once\n\nnamespace vg8::notenet\n{\n')
    for n, a in A.items():
        v = np.asarray(a, np.float32).ravel(); f.write(f'\talignas(16) inline constexpr float {n}[{len(v)}] = {{\n')
        s = [repr(float('%.8g' % x)) for x in v]
        for i in range(0, len(s), 16): f.write('\t\t' + ', '.join(x + 'f' for x in s[i:i+16]) + ',\n')
        f.write('\t};\n')
    f.write('}\n')
print({n: np.asarray(a).size for n, a in A.items()})
