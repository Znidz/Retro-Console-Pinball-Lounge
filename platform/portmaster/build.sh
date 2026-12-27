#!/bin/sh
# build.sh: the version for the Linux handhelds (PortMaster) - build/portmaster/pinball-lounge.aarch64, and the folder and the zip to
# put on the device (build/pinball-lounge.zip). No ROM is in it.
#
# Needs zig (its clang and the headers of an old C library: the program starts on every system since that one), the headers of SDL2
# (the library itself is the device's, looked for as the program starts), llvm-nm, llvm-objcopy, zip.
#
#   ZIG       zig (default: zig)
#   GLIBC     the oldest C library (default: 2.27)
#   SDL_INC   the folder of SDL.h (default: /usr/include/SDL2)
set -e
cd "$(dirname "$0")/../.."
ZIG=${ZIG:-zig}
GLIBC=${GLIBC:-2.27}
SDL_INC=${SDL_INC:-/usr/include/SDL2}
NM=${LLVM_NM:-llvm-nm}
OBJCOPY=${LLVM_OBJCOPY:-llvm-objcopy}
OUT=build/portmaster
O=$OUT/obj
rm -rf build/portmaster
mkdir -p "$O/inc"
# the headers of SDL2 alone (beside them, those of this computer's own C library), Debian's configuration in its place
cp "$SDL_INC"/*.h "$O/inc/"
real=/usr/include/$(uname -m)-linux-gnu/SDL2
if [ -d "$real" ]; then mkdir -p "$O/inc/SDL2"; cp "$real"/*.h "$O/inc/SDL2/"; fi

# the processors of these devices: Cortex-A35 (RK3326), A53 (H700), A55 (RK3566): code laid out for the slowest of them, that all run
CC="$ZIG cc -target aarch64-linux-gnu.$GLIBC -mcpu=cortex_a35 -mno-outline-atomics"
NO_X86="-DSDL_DISABLE_IMMINTRIN_H -DSDL_DISABLE_MMINTRIN_H -DSDL_DISABLE_XMMINTRIN_H -DSDL_DISABLE_EMMINTRIN_H -DSDL_DISABLE_PMMINTRIN_H -DSDL_DISABLE_MM3DNOW_H"
FLAGS="-O2 -fno-sanitize=undefined -fno-stack-protector -ffunction-sections -fdata-sections -DNDEBUG -DPB_ASM"
jobs=$(nproc 2>/dev/null || echo 2)

list() {    # list PREFIX OPTIONS FILES...: one command a line
    p=$1 opt=$2; shift 2
    for f in "$@"; do b=$(basename "$f"); echo "$CC $FLAGS $opt -c $f -o $O/$p${b%.*}.o"; done
}
MD_INC=
for d in $(find src/md -type d | sort); do MD_INC="$MD_INC -I$d"; done
{
    list "" "-std=gnu11 -Wall -Wextra -Wno-unused-function -I$O/inc $NO_X86" platform/portmaster/main_sdl.c platform/mobile/app.c platform/mobile/ui.c \
        platform/mobile/design.c platform/mobile/screen.c src/game/pinball.c src/game/srp.c src/game/kirby.c src/game/mermaid.c \
        src/game/backdrop.c src/core/gbc.c src/core/gbc_exec.c src/core/gbc_ppu.c src/core/gbc_apu.c src/core/cpu_a64.S
    list md_ "-std=gnu11 -w -DLSB_FIRST -DUSE_32BPP_RENDERING -DMAXROMSIZE=0x800000 $MD_INC" \
        $(find src/md -name '*.c' ! -name md_none.c ! -name s68kcpu.c | sort)
    list sn_ "-std=gnu11 -w" $(find src/sn -name '*.c' ! -name sn_none.c | sort)
    for f in $(find src/ag -name '*.c' ! -name ag_none.c | sort); do        # (files of the same name in several folders)
        echo "$CC $FLAGS -O3 -std=gnu11 -w -include src/ag/ag_build.h -Isrc/ag/mgba/include -Isrc/ag/mgba/src -c $f -o $O/ag_$(echo "${f%.c}" | tr / _).o"
    done
} > "$O/commands.txt"
xargs -P "$jobs" -I{} sh -c "{}" < "$O/commands.txt"
sh src/md/copies.sh "$O" "$NM" "$OBJCOPY" md_
$CC -s -Wl,--gc-sections -o "$OUT/pinball-lounge.aarch64" "$O"/*.o -lpthread -lm -ldl

# the folder of the port
P=$OUT/zip
mkdir -p "$P/pinball-lounge/roms" "$P/pinball-lounge/licenses"
cp platform/portmaster/port/*.sh "$P/"
cp platform/portmaster/port/pinball-lounge/* "$P/pinball-lounge/"
cp "$OUT/pinball-lounge.aarch64" "$P/pinball-lounge/"
cp src/md/gpgx/LICENSE.txt "$P/pinball-lounge/licenses/LICENSE.genesis-plus-gx.txt"
cp src/sn/lakesnes/LICENSE.txt "$P/pinball-lounge/licenses/LICENSE.lakesnes.txt"
cp src/ag/mgba/LICENSE.txt "$P/pinball-lounge/licenses/LICENSE.mgba.txt"
chmod +x "$P"/*.sh "$P/pinball-lounge/pinball-lounge.aarch64"
rm -f build/pinball-lounge.zip
(cd "$P" && zip -qr -X ../../pinball-lounge.zip .)
ls -l "$OUT/pinball-lounge.aarch64" build/pinball-lounge.zip
