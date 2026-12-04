CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
PKG_CFLAGS := $(shell pkg-config --cflags glib-2.0 gio-2.0 gobject-2.0)
PKG_LIBS   := $(shell pkg-config --libs glib-2.0 gio-2.0 gobject-2.0) -lssc

all: u880-hall-lid

u880-hall-lid: u880-hall-lid.c
	$(CC) $(CFLAGS) $(PKG_CFLAGS) -o $@ $< $(PKG_LIBS)

install: u880-hall-lid
	install -Dm755 u880-hall-lid /usr/local/bin/u880-hall-lid

clean:
	rm -f u880-hall-lid

.PHONY: all install clean
