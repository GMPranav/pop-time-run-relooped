import os

files = [os.path.join(r, f) for r, d, fs in os.walk('game/data') for f in fs if f.endswith('.jsm')]
print('Total jsm:', len(files))

def get_tex(c):
    pos = c.find('"TextureName"')
    if pos != -1:
        c1 = c.find(':', pos)
        if c1 != -1:
            q1 = c.find('"', c1)
            if q1 != -1:
                q2 = c.find('"', q1 + 1)
                if q2 != -1:
                    return c[q1 + 1:q2]
    pos = c.find('"DiffuseTexture"')
    if pos != -1:
        c1 = c.find(',', pos)
        if c1 != -1:
            q1 = c.find('"', c1)
            if q1 != -1:
                q2 = c.find('"', q1 + 1)
                if q2 != -1:
                    val = c[q1 + 1:q2]
                    if val not in ('AddressU', 'AddressV', 'Filter', 'Wrap', 'Clamp'):
                        return val
    return ''

matched = sum(1 for f in files if get_tex(open(f, errors='ignore').read()))
print(f'Matched: {matched} out of {len(files)}')

for f in files:
    tex = get_tex(open(f, errors='ignore').read())
    if 'Prince' in f or 'prince' in f or 'vortex' in f or 'weapon' in f:
        print(f'{os.path.basename(f)} -> {tex}')
