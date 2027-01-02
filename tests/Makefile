CC	= ppc-amigaos-gcc
CFLAGS	= -mcrt=newlib -O2 -Wall -Wextra

all: ctest tasktest

%: %.c
	$(CC) $(CFLAGS) -Wl,-s -o $@ $<

.PHONY: all
