CC      = cc
CFLAGS  = -std=c99 -O2 -Wall -Wextra -pedantic -Werror
LDFLAGS = -lX11 -lXinerama
PREFIX  = /usr/local
BIN_DIR = $(DESTDIR)$(PREFIX)/bin
XSESSIONS = $(DESTDIR)/usr/share/xsessions

all: lswm

lswm: lswm.c config.h
	$(CC) $(CFLAGS) -o $@ lswm.c $(LDFLAGS)

install: lswm
	install -Dm755 lswm $(BIN_DIR)/lswm
	install -Dm644 lswm.desktop $(XSESSIONS)/lswm.desktop

clean:
	rm -f lswm

.PHONY: all install clean
