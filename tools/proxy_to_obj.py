import struct
import sys

src = sys.argv[1]
dst = sys.argv[2]
with open(src, 'rb') as f:
    blob = f.read()
magic, version, header_bytes, joint_count, vertex_count, index_count, part_count, flags, lod, index_bytes, reserved = struct.unpack_from('<8s10I', blob, 0)
assert magic == b'JINPROXY', magic
assert header_bytes == 64
off = 64 + joint_count * 128 + part_count * 16
vertices = []
for i in range(vertex_count):
    pos = struct.unpack_from('<3f', blob, off + i * 48)
    vertices.append(pos)
index_off = off + vertex_count * 48
if index_bytes == 2:
    indices = struct.unpack_from('<' + 'H' * index_count, blob, index_off)
else:
    indices = struct.unpack_from('<' + 'I' * index_count, blob, index_off)
with open(dst, 'w') as f:
    f.write('# proxy body rest pose\n')
    for p in vertices:
        f.write(f'v {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}\n')
    for i in range(0, len(indices), 3):
        f.write(f'f {indices[i]+1} {indices[i+1]+1} {indices[i+2]+1}\n')
print('wrote', dst, 'verts', vertex_count, 'tris', index_count // 3)
