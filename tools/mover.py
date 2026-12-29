#!/usr/bin/env python3
"""Usage: mover.py cabeceras <carpeta> <1|2>"""
import os, re, shutil, struct, sys

import juego
from juego import IMAGE_BASE
from farlink import head_offset

STEPS = (0x30510000, 0x1ba74000)
NOT_ADDRESSES = {'host_font.h', 'host_mark.h', 'host_textures.h', 'host_pc_natives.h', 'vise_natives.h', 'host_loader.h', 'host_slack.h'}
NUMBERS = {'VP_VM_SIZE'}
LITERAL = re.compile(r'(?<![\w.])(0x[0-9a-fA-F]+|[1-9]\d*)(?=(?:ull|ul|u|ULL|UL|U)?\b)')


def image_end(folder):
    with open(f'{folder}/host_slack.h') as f:
        return int(re.search(r'VP_IMAGE_END (\d+)', f.read())[1])


def sources(folder):
    out = []
    for at, _, names in os.walk(folder, followlinks=True):
        rel = os.path.relpath(at, folder)
        if 'SDK' in rel.split(os.sep):
            continue
        out += [os.path.normpath(f'{rel}/{n}') for n in names if n.endswith(('.h', '.S', '.cpp')) and n not in NOT_ADDRESSES and not n.startswith('._')]
    return sorted(out)


def addresses(text, end):
    out = []
    for m in LITERAL.finditer(text):
        value = int(m[1], 0)
        before = text[text.rfind('\n', 0, m.start()) + 1:m.start()].split()
        if IMAGE_BASE <= value < end and not (before and before[-1] in NUMBERS):
            out.append((m.start(1), m.end(1), value))
    return out


def shifted(text, end, step):
    out, last = [], 0
    for a, b, value in addresses(text, end):
        out += [text[last:a], hex(value + step)]
        last = b
    return ''.join(out + [text[last:]])


def check_versions(folder, others):
    for other in others:
        for name in sources(folder):
            if not os.path.exists(f'{other}/{name}'):
                continue
            mine, theirs = ({v for _, _, v in addresses(open(f'{d}/{name}').read(), image_end(d))} for d in (folder, other))
            if len(mine) < 200 and mine & theirs:
                sys.exit(f'mover: {name}: {[hex(v) for v in mine & theirs]} vale igual en las dos versiones: ¿es una direccion? (NUMBERS)')


def headers(dst, step):
    game = juego.current()
    check_versions(game.out, [g.out for g in juego.games() if g.version != game.version and os.path.exists(f'{g.out}/host_slack.h')])
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(game.out, dst, ignore=shutil.ignore_patterns('._*'))
    end = image_end(game.out)
    with open(f'{dst}/host_slack.h') as f:
        text = f.read()
    with open(f'{dst}/host_slack.h', 'w') as f:
        f.write(re.sub(r'(VP_HOME )\d+', lambda m: f'{m[1]}{IMAGE_BASE + step}', text))
    for name in sources(dst):
        with open(f'{dst}/{name}') as f:
            text = f.read()
        with open(f'{dst}/{name}', 'w') as f:
            f.write(shifted(text, end, step))


def sites_between(plain, moved, step):
    if len(plain) != len(moved):
        sys.exit(f'mover: las dos capas no miden lo mismo ({len(plain)} y {len(moved)})')
    out, at = [], 0
    while at < len(plain):
        if plain[at:at + 4096] == moved[at:at + 4096]:
            at += 4096
            continue
        for i in range(at, min(at + 4096, len(plain))):
            if plain[i] == moved[i] or (out and i < out[-1] + 4):
                continue
            site = i - 2
            old, new = (struct.unpack_from('<I', d, site)[0] for d in (plain, moved))
            if new - old != step:
                sys.exit(f'mover: en {i:#x} cambia algo que no es una direccion ({old:#x} -> {new:#x})')
            out.append(site)
        at += 4096
    return out


def moved_by(plain, sites, step):
    out = bytearray(plain)
    for at in sites:
        struct.pack_into('<I', out, at, struct.unpack_from('<I', out, at)[0] + step)
    return bytes(out)


def main(path, first, second):
    plain, one, two = (open(p, 'rb').read() for p in (path, first, second))
    sites = sites_between(plain, one, STEPS[0])
    if moved_by(plain, sites, STEPS[1]) != two:
        sys.exit('mover: la tercera capa no sale igual: falta algun sitio')
    out = bytearray(plain + struct.pack(f'<{len(sites)}I', *sites))
    struct.pack_into('<Q', out, head_offset('move_sites'), len(sites))
    open(path, 'wb').write(out)
    print(f'capa movible: {len(sites)} direcciones del juego, comprobado con otra distancia')


if __name__ == '__main__':
    if sys.argv[1:2] == ['cabeceras'] and len(sys.argv) == 4:
        headers(sys.argv[2], STEPS[int(sys.argv[3]) - 1])
    elif sys.argv[1:2] == ['sitios'] and len(sys.argv) == 5:
        main(*sys.argv[2:])
    else:
        sys.exit(__doc__)
