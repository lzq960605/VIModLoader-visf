#!/usr/bin/env python3
import os
import re
import struct
import sys

HEAD = __file__.rsplit('/', 2)[0] + '/payload/head.h'
ALLOC, NOBITS, RELA, SYMTAB = 2, 8, 4, 2
R_GOTOFF64 = 25


def far_base():
    return int(re.search(r'#define VP_FAR (0x[0-9a-f]+)', open(HEAD).read())[1], 16)


def head_offset(field):
    body = open(HEAD).read().split('struct VpHead {')[1].split('\n};')[0]
    at = 0
    for line in body.splitlines():
        m = re.match(r'\s*uint(32|64)_t ([^;]+);', line)
        for name, count in re.findall(r'(\w+)(?:\[(\d+)\])?', m[2]) if m else ():
            if name == field:
                return at
            at += int(m[1]) // 8 * int(count or 1)
    sys.exit(f'farlink: no encuentro {field} en head.h')


def sections(elf):
    shoff, = struct.unpack_from('<Q', elf, 40)
    size, count, names = struct.unpack_from('<HHH', elf, 58)
    raw = [struct.unpack_from('<IIQQQQIIQQ', elf, shoff + i * size) for i in range(count)]
    text = raw[names][4]
    return [(elf[text + s[0]:elf.index(b'\0', text + s[0])].decode(), *s[1:]) for s in raw]


def image(elf, parts, base):
    out, end = bytearray(), 0
    for _, kind, _, addr, offset, size, *_ in sorted(parts, key=lambda s: s[3]):
        if not size:
            continue
        end = max(end, addr - base + size)
        if kind != NOBITS:
            out += bytes(addr - base - len(out)) + elf[offset:offset + size]
    return out, end


def symbol(elf, all_sections, name):
    table = next(s for s in all_sections if s[1] == SYMTAB)
    texts = all_sections[table[6]][4]
    for o in range(table[4], table[4] + table[5], 24):
        at, _, _, _, value, _ = struct.unpack_from('<IBBHQQ', elf, o)
        if elf.startswith(name + b'\0', texts + at):
            return value
    return 0


def pak_marks(path):
    if not path or not os.path.exists(path):
        return 0, 0
    stamp, _, must = struct.unpack_from('<QQQ', open(path, 'rb').read(40), 16)
    return stamp, must


def main(elf_path, bin_path, pak_path=None):
    elf, far = open(elf_path, 'rb').read(), far_base()
    all_sections = sections(elf)
    used = [s for s in all_sections if s[2] & ALLOC]
    near, _ = image(elf, [s for s in used if s[3] < far], 0)
    distant, far_size = image(elf, [s for s in used if s[3] >= far], far)
    got = symbol(elf, all_sections, b'_GLOBAL_OFFSET_TABLE_')
    sites = []
    for s in all_sections:
        if s[1] != RELA or s[2] & ALLOC:
            continue
        for o in range(s[4], s[4] + s[5], 24):
            where, info, _ = struct.unpack_from('<QQq', elf, o)
            if info & 0xffffffff != R_GOTOFF64:
                continue
            if where >= far:
                sys.exit('farlink: codigo en el trozo lejano')
            value, = struct.unpack_from('<q', near, where)
            if value + got >= far:
                sites.append(where)
    sites_at = 0
    if far_size:
        sites_at = far_size = (far_size + 15) & ~15
        distant += bytes(far_size - len(distant)) + struct.pack(f'<{len(sites)}I', *sorted(sites))
        far_size = len(distant)
    stamp, must = pak_marks(pak_path)
    for field, value in (('disk_stamp', stamp), ('disk_must', must), ('near_file', len(near)), ('far_file', len(distant)), ('far_size', far_size),
                         ('far_sites', sites_at), ('far_site_count', len(sites))):
        struct.pack_into('<Q', near, head_offset(field), value)
    open(bin_path, 'wb').write(near + distant)
    if far_size:
        print(f'trozo lejano: {far_size} bytes, {len(sites)} sitios; en el bloque quedan {len(near)}')


if __name__ == '__main__':
    main(*sys.argv[1:4])
