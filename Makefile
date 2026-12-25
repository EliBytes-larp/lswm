CC      = cc
CFLAGS  = -std=c11 -Os -Wall -Wextra -pedantic -Werror -MMD -MP -I/usr/include/freetype2
LDLIBS  = -lX11 -lXinerama -lXft
PREFIX  = /usr/local
BIN_DIR = $(DESTDIR)$(PREFIX)/bin
XSESSIONS = $(DESTDIR)/usr/share/xsessions
WM_SRC = lswm.c
WM_OBJ = $(WM_SRC:.c=.o)
DEPS   = $(WM_OBJ:.o=.d) ipc_client.d

all: install

build: lswm ipc_client

lswm: $(WM_OBJ)
	$(CC) $(CFLAGS) -o $@ $(WM_OBJ) $(LDLIBS)

ipc_client: ipc_client.o
	$(CC) $(CFLAGS) -o $@ ipc_client.o

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

install: build
	install -Dm755 lswm $(BIN_DIR)/lswm
	install -Dm755 ipc_client $(BIN_DIR)/ipc_client
	install -Dm644 lswm.desktop $(XSESSIONS)/lswm.desktop

clean:
	rm -f lswm ipc_client $(WM_OBJ) ipc_client.o $(DEPS)

-include $(DEPS)

.PHONY: all build install clean
