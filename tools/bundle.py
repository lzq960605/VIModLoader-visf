#!/usr/bin/env python3
import os, struct, sys


def main():
    out, prefix, folder = sys.argv[1:4]
    names = sorted(os.path.relpath(f'{where}/{n}', folder).replace(os.sep, '/')
                   for where, _, files in os.walk(folder) for n in files if not n.startswith('.'))
    data = b''
    for n in names:
        body, path = open(f'{folder}/{n}', 'rb').read(), (prefix + n).encode()
        data += struct.pack('<II', len(path), len(body)) + path + body
    data += struct.pack('<II', 0, 0)
    open(out, 'wb').write(data)
    print(f'{len(names)} ficheros, {len(data)} bytes')


if __name__ == '__main__':
    main()
