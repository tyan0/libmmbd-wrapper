# Makefile for cygmmbd.dll (64-bit Cygwin)

CC = gcc
CFLAGS ?= -O2 -g
WARNFLAGS = -Wall -Wextra -Wstrict-prototypes -Wmissing-prototypes
LDFLAGS ?=

TARGET = cygmmbd-0.dll
BINDIR ?= /usr/bin

.PHONY: all compat install clean

all: $(TARGET)

$(TARGET): cygmmbd.c
	$(CC) $(CFLAGS) $(WARNFLAGS) -shared -o $@ $< $(LDFLAGS)

install: all
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)

clean:
	rm -f $(TARGET)
