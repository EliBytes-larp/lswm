CC      = cc
CFLAGS  = -std=c11 -Os -Wall -Wextra -pedantic -Werror -MMD -MP -I/usr/include/freetype2
LDLIBS  = -lX11 -lXinerama -lXft
PREFIX  = /usr/local
BIN     = $(DESTDIR)$(PREFIX)/bin
XSESS   = $(DESTDIR)/usr/share/xsessions
DEPS    = lswm.d

all: install
build: lswm
lswm: lswm.o
	$(CC) $(CFLAGS) -o $@ lswm.o $(LDLIBS)
%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<
install: build
	install -Dm755 lswm $(BIN)/lswm
clean:
	rm -f lswm lswm.o $(DEPS)
-include $(DEPS)
.PHONY: all build install clean
