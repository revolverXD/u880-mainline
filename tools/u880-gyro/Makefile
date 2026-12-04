CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
PKG_CFLAGS := $(shell pkg-config --cflags glib-2.0 gio-2.0 gobject-2.0) -I/usr/include/libssc
PKG_LIBS   := $(shell pkg-config --libs glib-2.0 gio-2.0 gobject-2.0) -lssc -lm

all: u880-gyro

u880-gyro: u880-gyro.c
	$(CC) $(CFLAGS) $(PKG_CFLAGS) -o $@ $< $(PKG_LIBS)

install: u880-gyro
	install -Dm755 u880-gyro /usr/local/bin/u880-gyro

clean:
	rm -f u880-gyro

.PHONY: all install clean
