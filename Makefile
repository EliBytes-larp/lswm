CC      = cc
CFLAGS  = -std=c99 -Os -Wall -Wextra -pedantic -Werror -fno-asynchronous-unwind-tables -fno-unwind-tables -ffunction-sections -fdata-sections
LDFLAGS = -Wl,--gc-sections -s -lX11 -lXinerama
PREFIX  = /usr/local
BIN_DIR = $(DESTDIR)$(PREFIX)/bin
XSESSIONS = $(DESTDIR)/usr/share/xsessions
ISROOT := $(shell id -u)

all: lswm
# `sudo make`: compile AND install, so Mod+R in the running session
# execs the fresh binary (no logout). Plain `make` only compiles.
ifeq ($(ISROOT),0)
all: install
endif

lswm: lswm.c config.h
	$(CC) $(CFLAGS) -o $@ lswm.c $(LDFLAGS)

install: lswm
	install -Dm755 lswm $(BIN_DIR)/lswm
	install -Dm644 lswm.desktop $(XSESSIONS)/lswm.desktop

clean:
	rm -f lswm

.PHONY: all install clean
