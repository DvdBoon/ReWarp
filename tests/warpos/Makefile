NDK	= /opt/sdk/NDK3.2/Include_H
LIB68K	= $(VBCC)/targets/m68k-amigaos/lib

all: warptest

ppcpart.o: ppcpart.c
	vbccppc -quiet -c99 $< -o=ppcpart.s -poweropen -sc -O=1
	vasmppc_std -quiet -Fhunk -sdreg=2 -opt-branch -nowarn=62 ppcpart.s -o $@

warptest.o: warptest.c
	vc +aos68k -c99 -O1 -I$(NDK) -c $< -o $@

warptest: warptest.o ppcpart.o
	vlink -bamigaehf -x -Bstatic -Cvbcc -nostdlib -mrel -s $(LIB68K)/startup.o $^ -L$(LIB68K) -lvc -o $@

.PHONY: all
