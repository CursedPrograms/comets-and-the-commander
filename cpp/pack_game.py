"""Packs the web game into obj/game.pack (and obj/pack.h with its version), for the exe to carry inside it.

    python pack_game.py

The exe unpacks it into %LOCALAPPDATA%\\Cursed Entertainment\\Comets and the Commander\\game once per version and
shows it from there, so the game itself stays the normal HTML, CSS and JS files the web version is made of.
three.js comes from vendor/ instead of the CDN, so the exe plays offline.
"""
import hashlib
import pathlib
import struct

here = pathlib.Path(__file__).resolve().parent
game = here.parent
CDN = 'https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/three.min.js'

files = []          # (path in the pack, bytes)
index = (game / 'index.html').read_text(encoding='utf-8')
assert CDN in index, 'index.html no longer loads three.js r128 from the CDN: update pack_game.py'
files.append(('index.html', index.replace(CDN, 'vendor/three.min.js').encode('utf-8')))
files.append(('vendor/three.min.js', (here / 'vendor' / 'three.min.js').read_bytes()))
for folder in ('scripts', 'styles', 'audio', 'images', 'pages'):
    for f in sorted((game / folder).rglob('*')):
        if f.is_file():
            files.append((f.relative_to(game).as_posix(), f.read_bytes()))
files.append(('LICENSE', (game / 'LICENSE').read_bytes()))

# the pack: "CCPK", a count, then for each file its path length, path, size and bytes (little-endian)
blob = bytearray(b'CCPK' + struct.pack('<I', len(files)))
for name, data in files:
    n = name.encode('utf-8')
    blob += struct.pack('<I', len(n)) + n + struct.pack('<I', len(data)) + data
version = hashlib.sha1(blob).hexdigest()[:16]

obj = here / 'obj'
obj.mkdir(exist_ok=True)
(obj / 'game.pack').write_bytes(bytes(blob))
(obj / 'pack.h').write_text('// Made by pack_game.py: the packed game\'s version.\n#pragma once\n#define PACK_VERSION L"%s"\n' % version,
                            encoding='utf-8', newline='\n')
print('packed %d files, %.1f MB, version %s' % (len(files), len(blob) / 1e6, version))
