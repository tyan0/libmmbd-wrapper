# Makefile for cygmmbd.dll (64-bit Cygwin)

CC = gcc
CFLAGS ?= -O2 -g
WARNFLAGS = -Wall -Wextra -Wstrict-prototypes -Wmissing-prototypes
LDFLAGS ?=

TARGET = cygmmbd.dll
# The current Cygwin libbluray dl_posix.c patch asks dlopen() for
# "<name>-0.dll" (version "0"), so also provide this copy.
COMPAT_TARGET = cygmmbd-0.dll
BINDIR ?= /usr/bin

.PHONY: all compat install clean

all: $(TARGET) $(COMPAT_TARGET)

$(TARGET): cygmmbd.c
	$(CC) $(CFLAGS) $(WARNFLAGS) -shared -o $@ $< $(LDFLAGS)

$(COMPAT_TARGET): $(TARGET)
	cp -f $< $@

compat: $(COMPAT_TARGET)

install: all
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)
	install -m 755 $(COMPAT_TARGET) $(DESTDIR)$(BINDIR)/$(COMPAT_TARGET)

clean:
	rm -f $(TARGET) $(COMPAT_TARGET)
