# Minimal glTF/GLB reader + quaternion/matrix helpers (numpy) for retargeting animations.
import json, struct, os
import numpy as np

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

class Gltf:
    def __init__(self, path):
        self.dir = os.path.dirname(path)
        if path.endswith('.glb'):
            b = open(path, 'rb').read()
            jl = struct.unpack('<I', b[12:16])[0]
            self.j = json.loads(b[20:20 + jl])
            off = 20 + jl
            bl = struct.unpack('<I', b[off:off + 4])[0]
            self.buffers = [b[off + 8:off + 8 + bl]]
        else:
            self.j = json.load(open(path))
            self.buffers = [open(os.path.join(self.dir, bf['uri']), 'rb').read() for bf in self.j['buffers']]
        self.nodes = self.j['nodes']
        self.parent = {}
        for i, n in enumerate(self.nodes):
            for c in n.get('children', []): self.parent[c] = i

    def acc(self, idx):
        a = self.j['accessors'][idx]
        bv = self.j['bufferViews'][a['bufferView']]
        dt = CT[a['componentType']]; nc = NC[a['type']]
        start = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        stride = bv.get('byteStride', 0)
        itemsize = np.dtype(dt).itemsize * nc
        buf = self.buffers[bv['buffer']]
        if stride and stride != itemsize:
            out = np.empty((a['count'], nc), dt)
            for i in range(a['count']):
                out[i] = np.frombuffer(buf, dt, nc, start + i * stride)
            return out
        return np.frombuffer(buf, dt, a['count'] * nc, start).reshape(a['count'], nc).astype(np.float64 if dt == np.float32 else dt)

    def trs(self, i):
        n = self.nodes[i]
        if 'matrix' in n:
            m = np.array(n['matrix']).reshape(4, 4).T
            return mat_to_trs(m)
        return (np.array(n.get('translation', [0, 0, 0]), float), np.array(n.get('rotation', [0, 0, 0, 1]), float), np.array(n.get('scale', [1, 1, 1]), float))

def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return np.array([aw*bx + ax*bw + ay*bz - az*by, aw*by - ax*bz + ay*bw + az*bx, aw*bz + ax*by - ay*bx + az*bw, aw*bw - ax*bx - ay*by - az*bz])
def qinv(q): return np.array([-q[0], -q[1], -q[2], q[3]]) / np.dot(q, q)
def qnorm(q): return q / np.linalg.norm(q)
def qrot(q, v):
    p = np.array([v[0], v[1], v[2], 0.0])
    return qmul(qmul(q, p), qinv(q))[:3]
def qslerp(a, b, t):
    d = np.dot(a, b)
    if d < 0: b = -b; d = -d
    if d > 0.9995: return qnorm(a + (b - a) * t)
    th = np.arccos(d); s = np.sin(th)
    return (np.sin((1 - t) * th) * a + np.sin(t * th) * b) / s
def q_from_to(u, v):
    u = u / np.linalg.norm(u); v = v / np.linalg.norm(v)
    d = np.dot(u, v)
    if d < -0.999999:
        ax = np.cross([1, 0, 0], u)
        if np.linalg.norm(ax) < 1e-6: ax = np.cross([0, 1, 0], u)
        ax /= np.linalg.norm(ax)
        return np.array([ax[0], ax[1], ax[2], 0.0])
    c = np.cross(u, v)
    return qnorm(np.array([c[0], c[1], c[2], 1 + d]))
def q_to_mat(q):
    x, y, z, w = q
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
def mat3_to_q(m):
    t = m[0,0] + m[1,1] + m[2,2]
    if t > 0:
        s = np.sqrt(t + 1) * 2; return qnorm(np.array([(m[2,1]-m[1,2])/s, (m[0,2]-m[2,0])/s, (m[1,0]-m[0,1])/s, 0.25*s]))
    i = int(np.argmax([m[0,0], m[1,1], m[2,2]]))
    if i == 0:
        s = np.sqrt(1 + m[0,0] - m[1,1] - m[2,2]) * 2; return qnorm(np.array([0.25*s, (m[0,1]+m[1,0])/s, (m[0,2]+m[2,0])/s, (m[2,1]-m[1,2])/s]))
    if i == 1:
        s = np.sqrt(1 + m[1,1] - m[0,0] - m[2,2]) * 2; return qnorm(np.array([(m[0,1]+m[1,0])/s, 0.25*s, (m[1,2]+m[2,1])/s, (m[0,2]-m[2,0])/s]))
    s = np.sqrt(1 + m[2,2] - m[0,0] - m[1,1]) * 2; return qnorm(np.array([(m[0,2]+m[2,0])/s, (m[1,2]+m[2,1])/s, 0.25*s, (m[1,0]-m[0,1])/s]))
def trs_to_mat(t, r, s):
    m = np.eye(4); m[:3, :3] = q_to_mat(r) * s; m[:3, 3] = t; return m
def mat_to_trs(m):
    t = m[:3, 3].copy(); sc = np.linalg.norm(m[:3, :3], axis=0)
    r = mat3_to_q(m[:3, :3] / sc); return t, r, sc
