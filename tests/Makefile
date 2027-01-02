CC	= ppc-amigaos-gcc
STRIP	= ppc-amigaos-strip
CFLAGS	= -mcrt=newlib -O2 -Wall -Wextra

all: ctest tasktest aligntest crashtest

%: %.c
	$(CC) $(CFLAGS) -o $@ $<
	$(STRIP) $@

.PHONY: all
