NDK ?= /sys/NDK
NDK_GCC ?= ndk-gcc
FLEXCAT ?= FlexCat
CC ?= m68k-linux-gnu-gcc
ELF2HUNK ?= elf2hunk

POSIX_FLAGS ?=

.PHONY: all clean

all: 01_hello_hunk 02_datatypes_demo 03_flexcat 04_intuition_window 05_posix_amiga_hybrid 06_rtg_picasso96_demo 07_ahi_audio_demo 08_midi_camd_demo 09_scanner_demo 10_wb_surface_demo DemoGauge.mcc 11_mui_showcase 13_amiga_wb_reaction_app

01_hello_hunk: 01_hello_hunk.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

02_datatypes_demo: 02_datatypes_demo.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

03_flexcat:
	$(MAKE) -C 03_flexcat_locale NDK=$(NDK) NDK_GCC=$(NDK_GCC) FLEXCAT=$(FLEXCAT) CC=$(CC) ELF2HUNK=$(ELF2HUNK)

04_intuition_window: 04_intuition_window.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

05_posix_amiga_hybrid: 05_posix_amiga_hybrid.c
	$(NDK_GCC) --posix --ndk=$(NDK) --cc=$(CC) $(POSIX_FLAGS) -o $@ $<

06_rtg_picasso96_demo: 06_rtg_picasso96_demo.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

07_ahi_audio_demo: 07_ahi_audio_demo.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

08_midi_camd_demo: 08_midi_camd_demo.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

09_scanner_demo: 09_scanner_demo.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

10_wb_surface_demo: 10_wb_surface_demo.c
	$(NDK_GCC) --posix --ndk=$(NDK) --cc=$(CC) $(POSIX_FLAGS) -o $@ $<

DemoGauge.mcc: 12_mui_external_mcc.c
	$(CC) -m68060 -Os -ffreestanding -fno-pic -fno-pie -fno-common -fno-stack-protector -nostdlib -I$(NDK)/Include_H -Wl,-q -T $(NDK)/Lib/amiga_hunk.ld $< -lgcc -o $@.elf.tmp
	$(ELF2HUNK) $@.elf.tmp $@
	rm -f $@.elf.tmp

11_mui_showcase: 11_mui_showcase.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

13_amiga_wb_reaction_app: 13_amiga_wb_reaction_app.c
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $@ $<

clean:
	rm -f 01_hello_hunk 02_datatypes_demo 04_intuition_window 05_posix_amiga_hybrid 06_rtg_picasso96_demo 07_ahi_audio_demo 08_midi_camd_demo 09_scanner_demo 10_wb_surface_demo DemoGauge.mcc 11_mui_showcase 13_amiga_wb_reaction_app
	$(MAKE) -C 03_flexcat_locale clean
