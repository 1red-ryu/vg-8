# reference.py <wav or raw f32> <rate> <start s> <out prefix>: what the original model says about one window
import os, sys, numpy as np, onnxruntime as ort; from scipy.signal import resample_poly; import basic_pitch
x = np.fromfile(sys.argv[1], '<f4'); r = int(sys.argv[2]); x = x[int(float(sys.argv[3]) * r):][:r * 2 + r // 2]; x = resample_poly(x, 147, r // 150)[:43844].astype('<f4'); assert len(x) == 43844
s = ort.InferenceSession(os.path.dirname(basic_pitch.__file__) + '/saved_models/icassp_2022/nmp.onnx', providers=['CPUExecutionProvider'])
n, o = s.run(['StatefulPartitionedCall:1', 'StatefulPartitionedCall:2'], {s.get_inputs()[0].name: x[None, :, None]})
x.tofile(sys.argv[4] + '.x'); n.astype('<f4').tofile(sys.argv[4] + '.n'); o.astype('<f4').tofile(sys.argv[4] + '.o')
