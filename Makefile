CC      = cc
CFLAGS  = -std=c11 -O3 -march=native -flto -Wall -Wextra -pedantic -Werror -MMD -MP -I/usr/include/freetype2
LDFLAGS = -flto
LDLIBS  = -lX11 -lXft
PREFIX  = /usr/local
BIN     = $(DESTDIR)$(PREFIX)/bin

all: lswm
lswm: lswm.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ lswm.o $(LDLIBS)
%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<
install: all
	install -Dm755 lswm $(BIN)/lswm
clean:
	rm -f lswm lswm.o lswm.d
-include lswm.d
.PHONY: all install clean
