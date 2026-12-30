NDK ?= /sys/NDK
NDK_GCC ?= ndk-gcc
FLEXCAT ?= FlexCat
CC ?= m68k-linux-gnu-gcc
ELF2HUNK ?= elf2hunk
OUT ?= demo_locale

all: $(OUT) Catalogs/deutsch/demo.catalog demo_cat.h

Catalogs/deutsch/demo.catalog: demo.cd demo_de.ct
	mkdir -p Catalogs/deutsch
	$(FLEXCAT) demo.cd demo_de.ct CATALOG=Catalogs/deutsch/demo.catalog VERBOSE

demo_cat.h: demo.cd
	$(FLEXCAT) demo.cd HEADER=demo_cat.h,$(NDK)/FlexCat/C_h.sd

$(OUT): main.c demo_cat.h
	$(NDK_GCC) --ndk=$(NDK) --cc=$(CC) --elf2hunk=$(ELF2HUNK) -o $(OUT) main.c

clean:
	rm -f $(OUT) demo_cat.h Catalogs/deutsch/demo.catalog
