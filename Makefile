# Pinball TC (Pokemon Pinball, table complete) - build everything from the C sources.
#
#   make windows    PinballNS.exe        (needs mingw-w64: x86_64-w64-mingw32-gcc, windres)
#   make android    PinballNS.apk        (needs clang + lld, Android headers, aapt, zipalign,
#                                         apksigner: see platform/android/build_apk.sh)
#   make tools      test tools for Linux (pbrun, pbdebug, uisim, audiotest, androidmock, pacetest, motiontest, ndicon,
#                   testrom, mdprobe; docs/TESTING.md)
#   make test ROM=path/to/rom.gbc        runs the automatic tests (the ROM is not included)
#
# On Windows without mingw-w64 / make: tools\build_msvc.bat (Visual Studio C compiler) builds
# the tools (and refreshtest, the refreshes of the PC's display) and PinballNS.exe.
# The other versions have their own scripts: platform/linux/build.sh, platform/macos/build_mac.sh,
# platform/ios/build_ipa.sh.

CC      ?= gcc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Wno-unused-function
WINCC   ?= x86_64-w64-mingw32-gcc
WINDRES ?= x86_64-w64-mingw32-windres
JDK_INC ?= $(firstword $(wildcard /usr/lib/jvm/*/include))

CORE   = src/core/gbc.c src/core/gbc_exec.c src/core/gbc_ppu.c src/core/gbc_apu.c
# the interpreter of the SM83 in assembly where there is one for the machine (ARM64 Linux, ELF);
# the x86-64 one (src/core/cpu_x64.asm) is for MASM: Windows, tools\build_msvc.bat
ifneq ($(filter aarch64 arm64,$(shell uname -m)),)
ifeq ($(shell uname -s),Linux)
CORE  += src/core/cpu_a64.S
CFLAGS += -DPB_ASM
endif
endif
# the games put aside too (platform/mobile/app.h, APP_ASIDE): make ALL_GAMES=1
ifdef ALL_GAMES
CFLAGS += -DAPP_ALL_GAMES
endif
# the Mega Drive: Genesis Plus GX (src/md/gpgx, its own licence) and its front end; its own options (the core's)
MD_SRC := $(sort $(filter-out src/md/md_none.c src/md/gpgx/m68k/s68kcpu.c,$(wildcard src/md/*.c src/md/gpgx/*.c src/md/gpgx/*/*.c src/md/gpgx/*/*/*.c)))
MD_DIRS := src/md $(sort $(dir $(wildcard src/md/gpgx/*.c src/md/gpgx/*/*.c src/md/gpgx/*/*/*.c)))
MD_CFLAGS = -O2 -std=gnu11 -w -DLSB_FIRST -DUSE_32BPP_RENDERING -DMAXROMSIZE=0x800000 $(addprefix -I,$(MD_DIRS))
OBJCOPY ?= objcopy
build/md.a: $(MD_SRC) $(wildcard src/md/*.h) src/md/copies.sh src/core/crew.h | build
	rm -rf build/mdobj && mkdir -p build/mdobj
	for f in $(MD_SRC); do $(CC) $(MD_CFLAGS) -c $$f -o build/mdobj/$$(basename $$f .c).o || exit 1; done
	sh src/md/copies.sh build/mdobj nm $(OBJCOPY)
	ar rcs $@ build/mdobj/*.o
# the Super Nintendo: LakeSnes (src/sn/lakesnes, MIT) and its front end
SN_SRC := $(sort $(filter-out src/sn/sn_none.c,$(wildcard src/sn/*.c src/sn/lakesnes/*.c)))
SN_CFLAGS = -O2 -std=gnu11 -Wall -Wextra
build/sn.a: $(SN_SRC) $(wildcard src/sn/*.h src/sn/lakesnes/*.h) src/core/crew.h | build
	rm -rf build/snobj && mkdir -p build/snobj
	for f in $(SN_SRC); do w=; case $$f in */lakesnes/*) w=-w ;; esac; $(CC) $(SN_CFLAGS) $$w -c $$f -o build/snobj/sn_$$(basename $$f .c).o || exit 1; done
	ar rcs $@ build/snobj/*.o
# the Game Boy Advance: mGBA (src/ag/mgba, MPL 2.0) and its front end; the options are in src/ag/ag_build.h
AG_SRC := $(sort $(filter-out src/ag/ag_none.c,$(shell find src/ag -name '*.c')))
AG_CFLAGS = -O2 -std=gnu11 -Wall -Wextra -include src/ag/ag_build.h -Isrc/ag/mgba/include -Isrc/ag/mgba/src
build/ag.a: $(AG_SRC) $(wildcard src/ag/*.h) src/core/crew.h | build
	rm -rf build/agobj && mkdir -p build/agobj
	for f in $(AG_SRC); do w=; case $$f in */mgba/*) w=-w ;; esac; $(CC) $(AG_CFLAGS) $$w -c $$f -o build/agobj/$$(echo $${f%.c} | tr / _).o || exit 1; done
	rm -f $@
	ar rcs $@ build/agobj/*.o
GAME   = src/game/pinball.c src/game/srp.c src/game/kirby.c src/game/mermaid.c src/game/backdrop.c build/md.a build/sn.a build/ag.a
MOBILE = platform/mobile/app.c platform/mobile/ui.c platform/mobile/design.c platform/mobile/screen.c
HDRS   = $(wildcard src/core/*.h src/md/*.h src/sn/*.h src/ag/*.h src/game/*.h src/front/*.h platform/mobile/*.h)

all: tools windows

tools: build/pbrun build/pbdebug build/uisim build/audiotest build/androidmock build/pacetest build/motiontest build/ndicon build/testrom build/mdprobe

build:
	mkdir -p build

build/pbrun: tools/pbrun.c $(GAME) $(CORE) $(HDRS) | build
	$(CC) $(CFLAGS) -o $@ tools/pbrun.c $(GAME) $(CORE) -lpthread -lm

build/pbdebug: tools/pbdebug.c $(GAME) $(CORE) $(HDRS) | build
	$(CC) $(CFLAGS) -o $@ tools/pbdebug.c $(GAME) $(CORE) -lpthread -lm

build/audiotest: tools/audiotest.c $(MOBILE) $(GAME) $(CORE) $(HDRS) | build
	$(CC) $(CFLAGS) -o $@ tools/audiotest.c $(MOBILE) $(GAME) $(CORE) -lpthread -lm

build/uisim: tools/uisim.c $(MOBILE) $(GAME) $(CORE) $(HDRS) | build
	$(CC) $(CFLAGS) -o $@ tools/uisim.c $(MOBILE) $(GAME) $(CORE) -lpthread -lm

build/uisim_gl: tools/uisim.c platform/android/gles_render.c $(MOBILE) $(GAME) $(CORE) $(HDRS) | build
	$(CC) $(CFLAGS) -DUISIM_GL -o $@ tools/uisim.c platform/android/gles_render.c $(MOBILE) $(GAME) $(CORE) -lpthread -lm -lEGL -lGLESv2

build/androidmock: tools/androidmock/androidmock.c platform/android/main_android.c platform/android/gles_render.c $(MOBILE) $(GAME) $(CORE) $(HDRS) | build
	$(CC) -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-incompatible-pointer-types -DPB_MOCK \
	    -Itools/androidmock/include -I$(JDK_INC) -I$(JDK_INC)/linux -o $@ \
	    tools/androidmock/androidmock.c platform/android/main_android.c platform/android/gles_render.c \
	    $(MOBILE) $(GAME) $(CORE) -lpthread -lm

build/pacetest: tools/pacetest.c src/front/pacing.h | build
	$(CC) $(CFLAGS) -o $@ tools/pacetest.c -lm

build/motiontest: tools/motiontest.c platform/mobile/motion.h | build
	$(CC) $(CFLAGS) -o $@ tools/motiontest.c -lm

build/ndicon: tools/ndicon.c platform/mobile/design.c $(GAME) $(CORE) $(HDRS) | build
	$(CC) $(CFLAGS) -o $@ tools/ndicon.c platform/mobile/design.c $(GAME) $(CORE) -lpthread -lm

build/mdprobe: tools/mdprobe.c build/md.a | build
	$(CC) $(CFLAGS) -o $@ tools/mdprobe.c build/md.a -lm

build/testrom: tools/testrom.c $(CORE) | build
	$(CC) $(CFLAGS) -o $@ tools/testrom.c $(CORE) -lm

build/pinball.ico: build/ndicon
	build/ndicon -ico $@

windows: build/PinballNS.exe

DESK = platform/desktop/desk.c platform/mobile/ui.c platform/mobile/design.c platform/mobile/screen.c

build/PinballNS.exe: platform/windows/main_win32.c platform/windows/pinball.rc platform/windows/pinball.manifest build/pinball.ico $(DESK) $(GAME) $(CORE) $(HDRS) platform/desktop/desk.h
	$(WINDRES) platform/windows/pinball.rc -O coff -o build/pinball_res.o
	$(WINCC) -O2 -std=c11 -Wall -Wextra -Wno-unused-function -DUNICODE -D_UNICODE -municode -mwindows -static-libgcc -o $@ \
	    platform/windows/main_win32.c $(DESK) $(GAME) $(CORE) build/pinball_res.o \
	    -lgdi32 -lwinmm -lcomdlg32 -lshell32 -luser32 -lm

android: build/ndicon
	platform/android/build_apk.sh

test: build/pbrun build/pbdebug build/uisim build/audiotest build/androidmock build/pacetest build/motiontest
	@test -n "$(ROM)" || (echo "usage: make test ROM=path/to/pokemon_pinball_us.gbc" && false)
	build/pacetest -seeds 50
	build/motiontest
	build/androidmock "$(ROM)"
	build/pbrun "$(ROM)" -check w:200 p:a:4 w:120 p:a:4 w:120 p:a:4 w:120 p:a:4 w:300 B:30000:1
	build/pbdebug "$(ROM)" -selftest
	build/pbdebug "$(ROM)" -frames 30000 -seed 11 -pause 1500
	build/pbdebug "$(ROM)" -frames 30000 -seed 13 -pause 1500
	rm -rf build/audiotest_data && mkdir -p build/audiotest_data && build/audiotest "$(ROM)" 100
	rm -rf build/uisim_data && build/uisim -dir build/uisim_data -shot build/ui import:"$(ROM)" w:200 s:title

clean:
	rm -rf build

.PHONY: all tools windows android test clean
