CC      = cc
CFLAGS  = -std=c11 -O3 -march=native -flto -Wall -Wextra -pedantic -Werror -MMD -MP -I/usr/include/freetype2
LDFLAGS = -flto
LDLIBS  = -lX11 -lXinerama -lXft
PREFIX  = /usr/local
BIN     = $(DESTDIR)$(PREFIX)/bin
DEPS    = lswm.d

all: build
build: lswm
debug: CFLAGS := -std=c11 -Og -g -Wall -Wextra -pedantic -Werror -MMD -MP -I/usr/include/freetype2
debug: LDFLAGS :=
debug: clean lswm
lswm: lswm.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ lswm.o $(LDLIBS)
%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<
install: build
	install -Dm755 lswm $(BIN)/lswm
clean:
	rm -f lswm lswm.o $(DEPS)
-include $(DEPS)
.PHONY: all build debug install clean
