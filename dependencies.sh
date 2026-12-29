#!/bin/sh
set -eu
VP=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

repo() {
    if [ -e "$VP/$1" ]; then echo "already there: $1"; return; fi
    git clone --quiet --no-checkout "$2" "$WORK/repo"
    git -C "$WORK/repo" checkout --quiet "$3"
    mkdir -p "$(dirname "$VP/$1")"; mv "$WORK/repo" "$VP/$1"
    echo "downloaded: $1"
}
file() {
    curl -fsSL -o "$1" "$2"
    echo "$3  $1" | shasum -a 256 -c - >/dev/null || { echo "not the expected version: $2" >&2; exit 1; }
}

repo mods/template https://github.com/0x000NULL/vicehook-plugin-template.git c888cbfce64fc4d258bd981f9f227bb82b519cba
repo ref/vicehook https://github.com/0x000NULL/vicehook.git e3ac8e77be0e904c4bec2809a6dc05cd7fe69f8b
repo ref/vise https://github.com/letilav0/vise.git 55d46f99bba3b9fd47bdf99e0f54cf17b2fecd41

if [ -e "$VP/ref/stb" ]; then echo "already there: ref/stb"; else
    URL=https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7
    mkdir "$WORK/stb"
    file "$WORK/stb/stb_image.h" $URL/stb_image.h dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020
    file "$WORK/stb/stb_truetype.h" $URL/stb_truetype.h 428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f
    mv "$WORK/stb" "$VP/ref/stb"; echo "downloaded: ref/stb"
fi
if [ -e "$VP/ref/selawik" ]; then echo "already there: ref/selawik"; else
    file "$WORK/s.zip" https://github.com/microsoft/Selawik/releases/download/1.01/Selawik_Release.zip 3f62c51e05e3b5a1e6241cf92a371f0be2ea1183aa87b30718bbd40832a8d423
    unzip -qj "$WORK/s.zip" '*selawk.ttf' '*selawksb.ttf' '*selawkb.ttf' -d "$WORK/selawik"
    mv "$WORK/selawik" "$VP/ref/selawik"; echo "downloaded: ref/selawik"
fi
FONTS=https://raw.githubusercontent.com/google/fonts/d50d12f162efc7bde4ce60f64b03949c56c9f317/ofl
if [ -e "$VP/ref/anton" ]; then echo "already there: ref/anton"; else
    mkdir "$WORK/anton"
    file "$WORK/anton/Anton-Regular.ttf" $FONTS/anton/Anton-Regular.ttf a4ba3a92350ebb031da0cb47630ac49eb265082ca1bc0450442f4a83ab947cab
    file "$WORK/anton/OFL.txt" $FONTS/anton/OFL.txt ee67e6ee22790b7929f1a3769ca2801d565c64b5a9096942c1adf5596de9c9e4
    mv "$WORK/anton" "$VP/ref/anton"; echo "downloaded: ref/anton"
fi
if [ -e "$VP/ref/barlowcondensed" ]; then echo "already there: ref/barlowcondensed"; else
    mkdir "$WORK/barlow"
    file "$WORK/barlow/BarlowCondensed-SemiBold.ttf" $FONTS/barlowcondensed/BarlowCondensed-SemiBold.ttf 7b619d14bc2327509a9ef32b0890f709626f7ecc9ff61191c2a4314c5499d2d9
    file "$WORK/barlow/OFL.txt" $FONTS/barlowcondensed/OFL.txt 186d750eb496a4c17a76385f82be6aea2ac1cf2de074a811d63786cf374ea73f
    mv "$WORK/barlow" "$VP/ref/barlowcondensed"; echo "downloaded: ref/barlowcondensed"
fi
