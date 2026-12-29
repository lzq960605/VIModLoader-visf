#!/usr/bin/env python3
import os, struct, sys

PAGE = 0x1000


def image_size(path):
    data = open(path, 'rb').read(0x1000)
    if data[:2] != b'MZ':
        return 0
    at, = struct.unpack_from('<I', data, 0x3c)
    if at + 84 > len(data) or data[at:at + 4] != b'PE\0\0':
        return 0
    return struct.unpack_from('<I', data, at + 24 + 56)[0]


def main():
    dlls = [f'{folder}/{f}' for folder in sys.argv[1:] if os.path.isdir(folder)
            for f in os.listdir(folder) if f.lower().endswith(('.dll', '.asi')) and not f.startswith('.')]
    total = sum((image_size(f) + PAGE - 1) // PAGE * PAGE for f in dlls)
    print(max(total, PAGE))


if __name__ == '__main__':
    main()
