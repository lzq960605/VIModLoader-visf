#!/usr/bin/env python3
import hashlib, os, re, shutil, struct, sys, unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from dllroom import image_size

LIST = 'viceport/sueltos.txt'

TEXT = open(os.path.join(HERE, '../port/rt/diskindex.h')).read()
RULE = {name: int(value, 0) for name, value in re.findall(r'#define (VP_\w+) (0x[0-9a-fA-F]+|\d+)u?\b', TEXT)}
ROOTS, PICTURES, DLLS = ('mods', 'plugins', 'scripts', 'packages'), ('.png', '.jpg', '.jpeg'), ('.dll', '.asi')
HEAD, ROW = struct.Struct('<IIIIQQQ'), struct.Struct('<QQQIIII')
FLAG_DLL, ALIGN = 1, 16
SINCE_1601 = 11644473600


def fold(name):
    return name.encode().lower()


def is_mod(name):
    parts = name.split('/')
    where = len(parts) == 2 and parts[0] in ('mods', 'plugins') or len(parts) == 4 and parts[0] == 'packages' and parts[2] == 'plugins'
    return where and parts[-1].lower().endswith(DLLS)


def walk(root):
    found = {}
    for base, top in [(root, top) for top in ROOTS]:
        for where, folders, files in os.walk(os.path.join(base, top)):
            folders.sort()
            for leaf in sorted(files):
                if leaf.startswith('.'):
                    continue
                path = os.path.join(where, leaf)
                name = unicodedata.normalize('NFC', os.path.relpath(path, base).replace(os.sep, '/'))
                if len(name.encode()) >= RULE['VP_DISK_NAME']:
                    print(f'fuera, nombre demasiado largo: {name}', file=sys.stderr)
                else:
                    found[fold(name)] = (name, path)
    if os.path.isfile(os.path.join(root, LIST)):
        found[fold(LIST)] = (LIST, os.path.join(root, LIST))
    return [found[key] for key in sorted(found)]


def share(files):
    keep, disk, big, line = [], [], [], []
    for name, path in files:
        size = os.path.getsize(path)
        if is_mod(name):
            (big if image_size(path) > RULE['VP_DLL_APART'] else keep).append((name, path))
        elif name.lower().endswith(PICTURES) or size > RULE['VP_KEEP_FILE']:
            disk.append((name, path))
        else:
            line.append((size, fold(name), (name, path)))
    used = sum(os.path.getsize(path) for _, path in keep)
    for size, _, item in sorted(line):
        if len(keep) == RULE['VP_KEEP_COUNT'] or used + size > RULE['VP_KEEP_ALL']:
            disk.append(item)
        else:
            keep.append(item)
            used += size
    return keep, disk, big


def write_pak(out, disk, big):
    rows, offsets, names, bodies = [], [], b'', []
    files = sorted(disk + big, key=lambda item: fold(item[0]))
    text = sum(len(name.encode()) + 1 for name, _ in files)
    at = first = -(-(HEAD.size + len(files) * (ROW.size + 8) + text) // ALIGN) * ALIGN
    for name, path in files:
        body = open(path, 'rb').read()
        time = (int(os.path.getmtime(path)) + SINCE_1601) * 10_000_000
        rows.append(ROW.pack(len(body), time, 0, 0, len(names), FLAG_DLL if (name, path) in big else 0, 0))
        offsets.append(struct.pack('<Q', at))
        names += name.encode() + b'\0'
        bodies.append(body + bytes(-len(body) % ALIGN))
        at += len(bodies[-1])
    index = b''.join(rows) + b''.join(offsets) + names
    digest = hashlib.sha256(index)
    for body in bodies:
        digest.update(body)
    stamp = int.from_bytes(digest.digest()[:8], 'little') or 1
    head = HEAD.pack(RULE['VP_PAK_MAGIC'], RULE['VP_DISK_VERSION'], len(files), len(names), stamp, at, int(bool(big)))
    with open(out, 'wb') as f:
        f.write((head + index).ljust(first, b'\0'))
        f.writelines(bodies)
    return at


def main():
    root, memory, out = sys.argv[1:4]
    keep, disk, big = share(walk(root))
    os.makedirs(os.path.join(memory, 'mods'), exist_ok=True)
    for name, path in keep:
        to = os.path.join(memory, name)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        shutil.copyfile(path, to)
    if os.path.exists(out):
        os.unlink(out)
    if disk or big:
        size = write_pak(out, disk, big)
        print(f'files.pak: {len(disk) + len(big)} ficheros, {size} bytes' + ''.join(f'; DLL aparte: {name}' for name, _ in big))
    print(f'en memoria: {len(keep)} ficheros, {sum(os.path.getsize(p) for _, p in keep)} bytes')


if __name__ == '__main__':
    main()
