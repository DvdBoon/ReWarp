HOST	= aos4	# can be overriden when calling make

include Makefile.inc.$(strip $(HOST))

CC	= $(CROSS)gcc
AS	= $(CROSS)as
ASOPTS	= -mregnames -m403 -many
CFLAGS	= -O2 -Wall -Wextra -Werror -ffreestanding -fno-common -msoft-float -mno-strict-align -Wno-deprecated-declarations -D__USE_BASETYPE__
LDOPTS	= -nostdlib -Wl,-e,_start -Wl,-s
LHA	= lha

DISTRIBUTION = ReWarp.lha
OBJS	= powerlib.o lists.o tags.o timeval.o semaphores.o memory.o messages.o signals.o tasks.o runppc.o run68k.o cache.o traps.o stack.o
POWERPC_LIB = powerpc.library

$(POWERPC_LIB): $(OBJS)
	$(CC) $(LDOPTS) -o $@ $(OBJS)

powerlib.o: powerlib.s ppcdefines.i emulation.i ppcmacros-std.i interfaces.i
	$(AS) $(ASOPTS) -o $@ powerlib.s

%.o: %.c warpbase.h runppc.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	$(RM) $(OBJS) $(POWERPC_LIB) $(DISTRIBUTION)

distribution: $(POWERPC_LIB)
	$(LHA) a $(DISTRIBUTION) $(POWERPC_LIB)

.PHONY: clean distribution
