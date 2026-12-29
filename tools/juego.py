#!/usr/bin/env python3
"""Usage: see README.md"""
import os, re, sys
from collections import namedtuple

GAME = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'game')
IMAGE_BASE = 0x400000
Game = namedtuple('Game', 'version out')


def games():
    return [Game(name, f'{GAME}/{name}') for name in sorted(os.listdir(GAME)) if re.fullmatch(r'\d\d\.\d{3}\.\d{3}', name)]


def current():
    known, wanted = games(), os.environ.get('VP_GAME')
    for game in known:
        if wanted in (None, '', game.version):
            return game
    sys.exit(f'juego: no conozco la version {wanted}; hay: ' + ' '.join(g.version for g in known))


def main():
    what = sys.argv[1] if len(sys.argv) == 2 else ''
    if what == 'dir':
        print(current().out)
    elif what == 'version':
        print(current().version)
    elif what == 'lista':
        print('\n'.join(g.version for g in games()))
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
