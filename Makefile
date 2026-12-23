CC      = cc
CFLAGS  = -std=c11 -Os -Wall -Wextra -pedantic -Werror -MMD -MP -I/usr/include/freetype2
LDFLAGS =
LDLIBS  = -lX11 -lXinerama -lXft
PREFIX  = /usr/local
BIN_DIR = $(DESTDIR)$(PREFIX)/bin
XSESSIONS = $(DESTDIR)/usr/share/xsessions
ISROOT := $(shell id -u)

WM_SRC = lswm.c wm.c ipc.c
WM_OBJ = $(WM_SRC:.c=.o)
DEPS   = $(WM_OBJ:.o=.d) ipc_client.d

all: lswm ipc_client
ifeq ($(ISROOT),0)
all: install
endif

lswm: $(WM_OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(WM_OBJ) $(LDLIBS)

ipc_client: ipc_client.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ ipc_client.o

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

install: lswm ipc_client
	install -Dm755 lswm $(BIN_DIR)/lswm
	install -Dm755 ipc_client $(BIN_DIR)/ipc_client
	install -Dm644 lswm.desktop $(XSESSIONS)/lswm.desktop

clean:
	rm -f lswm ipc_client $(WM_OBJ) ipc_client.o $(DEPS)

-include $(DEPS)

.PHONY: all install clean
