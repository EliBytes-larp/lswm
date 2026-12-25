#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xinerama.h>
#include <X11/keysym.h>
#include <X11/Xft/Xft.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

enum NetAtom {
	NetSupported, NetWMName, NetWMState, NetWMStateFullscreen,
	NetActiveWindow, NetWMWindowType, NetWMWindowTypeDialog,
	NetWMWindowTypeDock, NetWMWindowTypeDesktop, NetClientList,
	NetCurrentDesktop, NetNumberOfDesktops, NetWMStrut,
	NetWMStrutPartial, NetWorkarea, NetSupportingWMCheck,
	NetLSWMState, NetLSWMTags, NetCloseWindow, NetWMWindowOpacity, NetLast
};

enum WmAtom { WmProtocols, WmDeleteWindow, WmState, WmTakeFocus, WmLast };

typedef struct {
	Atom net[NetLast];
	Atom wm[WmLast];
	Atom utf8;
} Atoms;

typedef struct { int x, y, width, height; } EwmhRect;

typedef struct {
	long left, right, top, bottom;
	long left_start_y, left_end_y, right_start_y, right_end_y;
	long top_start_x, top_end_x, bottom_start_x, bottom_end_x;
} EwmhStrut;

typedef enum { EwmhStateClear, EwmhStateSet, EwmhStateToggle } EwmhStateAction;

typedef struct {
	unsigned int width;
	unsigned long focused, unfocused;
	Colormap colormap;
} Borders;

#define IPC_SOCKET_NAME "lswm"
#define IPC_SOCKET_PATH "/tmp/" IPC_SOCKET_NAME ".sock"
#define IPC_MAX_CLIENTS 16
#define IPC_INPUT_CAP 512
#define IPC_OUTPUT_CAP 1024

typedef struct {
	int fd;
	char input[IPC_INPUT_CAP];
	size_t input_len;
	char output[IPC_OUTPUT_CAP];
	size_t output_len, output_off;
	int closing;
} IpcClient;

typedef struct {
	int listen_fd;
	IpcClient clients[IPC_MAX_CLIENTS];
} Ipc;

typedef void (*IpcCmdFn)(char *line, char *reply, size_t reply_size);

static const char *const net_names[NetLast] = {
	[NetSupported] = "_NET_SUPPORTED",
	[NetWMName] = "_NET_WM_NAME",
	[NetWMState] = "_NET_WM_STATE",
	[NetWMStateFullscreen] = "_NET_WM_STATE_FULLSCREEN",
	[NetActiveWindow] = "_NET_ACTIVE_WINDOW",
	[NetWMWindowType] = "_NET_WM_WINDOW_TYPE",
	[NetWMWindowTypeDialog] = "_NET_WM_WINDOW_TYPE_DIALOG",
	[NetWMWindowTypeDock] = "_NET_WM_WINDOW_TYPE_DOCK",
	[NetWMWindowTypeDesktop] = "_NET_WM_WINDOW_TYPE_DESKTOP",
	[NetClientList] = "_NET_CLIENT_LIST",
	[NetCurrentDesktop] = "_NET_CURRENT_DESKTOP",
	[NetNumberOfDesktops] = "_NET_NUMBER_OF_DESKTOPS",
	[NetWMStrut] = "_NET_WM_STRUT",
	[NetWMStrutPartial] = "_NET_WM_STRUT_PARTIAL",
	[NetWorkarea] = "_NET_WORKAREA",
	[NetSupportingWMCheck] = "_NET_SUPPORTING_WM_CHECK",
	[NetLSWMState] = "_LSWM_STATE",
	[NetLSWMTags] = "_LSWM_TAGS",
	[NetCloseWindow] = "_NET_CLOSE_WINDOW",
	[NetWMWindowOpacity] = "_NET_WM_WINDOW_OPACITY",
};
static const char *const wm_names[WmLast] = {
	[WmProtocols] = "WM_PROTOCOLS",
	[WmDeleteWindow] = "WM_DELETE_WINDOW",
	[WmState] = "WM_STATE",
	[WmTakeFocus] = "WM_TAKE_FOCUS",
};
static void atoms_init(Atoms *atoms, Display *dpy) {
	for (int i = 0; i < NetLast; i++) atoms->net[i] = XInternAtom(dpy, net_names[i], False);
	for (int i = 0; i < WmLast; i++) atoms->wm[i] = XInternAtom(dpy, wm_names[i], False);
	atoms->utf8 = XInternAtom(dpy, "UTF8_STRING", False);
}
static int atoms_has(Display *dpy, Window w, Atom prop, Atom value) {
	Atom type; int format; unsigned long n, after; unsigned char *data = NULL;
	if (XGetWindowProperty(dpy, w, prop, 0, 128, False, XA_ATOM, &type, &format, &n, &after, &data) != Success || !data) return 0;
	int found = 0;
	if (format == 32)
		for (unsigned long i = 0; i < n; i++)
			if ((Atom)((long *)data)[i] == value) { found = 1; break; }
	XFree(data);
	return found;
}
static int atoms_get(Display *dpy, Window w, Atom prop, Atom type, unsigned char **data, unsigned long *nitems, int *format) {
	Atom actual; int actual_format; unsigned long after; unsigned char *value = NULL;
	*data = NULL; *nitems = 0; *format = 0;
	if (XGetWindowProperty(dpy, w, prop, 0, 128, False, type, &actual, &actual_format, nitems, &after, &value) != Success || !value) return 0;
	if (type != AnyPropertyType && actual != type) { XFree(value); *nitems = 0; return 0; }
	*data = value; *format = actual_format;
	return 1;
}
static void atoms_set_atoms(Display *dpy, Window w, Atom prop, const Atom *values, int count) {
	if (count > 0) XChangeProperty(dpy, w, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)values, count);
}
static void atoms_set_cardinal(Display *dpy, Window w, Atom prop, long value) {
	XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&value, 1);
}
static void atoms_set_cardinals(Display *dpy, Window w, Atom prop, const long *values, int count) {
	if (count > 0) XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace, (const unsigned char *)values, count);
}
static void atoms_set_window(Display *dpy, Window w, Atom prop, Window value) {
	long data = (long)value;
	XChangeProperty(dpy, w, prop, XA_WINDOW, 32, PropModeReplace, (unsigned char *)&data, 1);
}
static int has_protocol(Display *dpy, Window w, const Atoms *atoms, Atom protocol) {
	return atoms_has(dpy, w, atoms->wm[WmProtocols], protocol);
}
static void send_protocol(Display *dpy, Window w, const Atoms *atoms, Atom protocol) {
	XEvent ev; memset(&ev, 0, sizeof(ev));
	ev.type = ClientMessage;
	ev.xclient.window = w;
	ev.xclient.message_type = atoms->wm[WmProtocols];
	ev.xclient.format = 32;
	ev.xclient.data.l[0] = (long)protocol;
	ev.xclient.data.l[1] = (long)CurrentTime;
	XSendEvent(dpy, w, False, NoEventMask, &ev);
}
static void icccm_set_wm_state(Display *dpy, Window w, const Atoms *atoms, long state) {
	long data[2] = { state, (long)None };
	XChangeProperty(dpy, w, atoms->wm[WmState], atoms->wm[WmState], 32, PropModeReplace, (unsigned char *)data, 2);
}
static void ewmh_set_supported(Display *dpy, Window root, const Atoms *atoms) {
	static const int ids[] = {
		NetSupported, NetWMName, NetWMState, NetWMStateFullscreen, NetActiveWindow,
		NetWMWindowType, NetWMWindowTypeDialog, NetWMWindowTypeDock, NetWMWindowTypeDesktop,
		NetClientList, NetCurrentDesktop, NetNumberOfDesktops, NetWMStrut,
		NetWMStrutPartial, NetWorkarea, NetSupportingWMCheck, NetCloseWindow,
	};
	Atom supported[sizeof(ids)/sizeof(ids[0])];
	for (size_t i = 0; i < sizeof(ids)/sizeof(ids[0]); i++) supported[i] = atoms->net[ids[i]];
	atoms_set_atoms(dpy, root, atoms->net[NetSupported], supported, (int)(sizeof(supported)/sizeof(supported[0])));
}
static void ewmh_set_client_list(Display *dpy, Window root, const Atoms *atoms, const Window *wins, size_t count) {
	if (count == 0) { XDeleteProperty(dpy, root, atoms->net[NetClientList]); return; }
	XChangeProperty(dpy, root, atoms->net[NetClientList], XA_WINDOW, 32, PropModeReplace, (const unsigned char *)wins, (int)count);
}
static void ewmh_set_active_window(Display *dpy, Window root, const Atoms *atoms, Window w) {
	if (w == None) XDeleteProperty(dpy, root, atoms->net[NetActiveWindow]);
	else atoms_set_window(dpy, root, atoms->net[NetActiveWindow], w);
}
static void widen_span(long *start, long *end) {
	if (*end < *start || (*start == 0 && *end == 0)) { *start = 0; *end = INT_MAX; }
}
static int ewmh_get_strut(Display *dpy, Window w, const Atoms *atoms, EwmhStrut *strut) {
	unsigned char *data = NULL;
	unsigned long n = 0;
	int format = 0, partial = 0, t;
	for (t = 0; t < 2; t++) {
		Atom prop = atoms->net[t ? NetWMStrut : NetWMStrutPartial];
		unsigned long need = t ? 4 : 12;
		if (atoms_get(dpy, w, prop, XA_CARDINAL, &data, &n, &format) && format == 32 && n >= need) {
			partial = !t;
			break;
		}
		if (data) { XFree(data); data = NULL; }
	}
	if (!data) return 0;
	memcpy(strut, data, (partial ? 12 : 4) * sizeof(long));
	XFree(data);
	if (!partial) {
		strut->left_start_y = strut->right_start_y = strut->top_start_x = strut->bottom_start_x = 0;
		strut->left_end_y = strut->right_end_y = strut->top_end_x = strut->bottom_end_x = INT_MAX;
	} else {
		long *s = (long *)strut;
		for (t = 4; t < 12; t += 2) widen_span(&s[t], &s[t + 1]);
	}
	return 1;
}
static void ewmh_set_fullscreen(Display *dpy, Window w, const Atoms *atoms, int on) {
	unsigned char *data = NULL; unsigned long n = 0; int format = 0;
	Atom states[32]; int count = 0, present = 0;
	if (atoms_get(dpy, w, atoms->net[NetWMState], XA_ATOM, &data, &n, &format) && format == 32) {
		long *v = (long *)data;
		for (unsigned long i = 0; i < n; i++) {
			if ((Atom)v[i] == atoms->net[NetWMStateFullscreen]) present = 1;
			else if (count < 31) states[count++] = (Atom)v[i];
		}
	}
	if (data) XFree(data);
	if ((on && present) || (!on && !present)) return;
	if (on) states[count++] = atoms->net[NetWMStateFullscreen];
	if (count > 0) atoms_set_atoms(dpy, w, atoms->net[NetWMState], states, count);
	else XDeleteProperty(dpy, w, atoms->net[NetWMState]);
}
static int alloc_color(Display *dpy, Colormap cmap, const char *spec, unsigned long *pixel) {
	XColor color;
	if (!spec || !*spec) return 0;
	if (!XParseColor(dpy, cmap, spec, &color)) return 0;
	if (!XAllocColor(dpy, cmap, &color)) return 0;
	*pixel = color.pixel;
	return 1;
}
static void borders_init(Borders *b, Display *dpy, int screen, unsigned int width, const char *focused, const char *unfocused) {
	memset(b, 0, sizeof(*b));
	b->colormap = DefaultColormap(dpy, screen);
	b->width = width;
	if (!alloc_color(dpy, b->colormap, focused, &b->focused)) {
		fprintf(stderr, "lswm: cannot allocate focused border colour '%s'\n", focused ? focused : "");
		if (!alloc_color(dpy, b->colormap, "#ffffff", &b->focused)) b->focused = WhitePixel(dpy, screen);
	}
	if (!alloc_color(dpy, b->colormap, unfocused, &b->unfocused)) {
		fprintf(stderr, "lswm: cannot allocate unfocused border colour '%s'\n", unfocused ? unfocused : "");
		if (!alloc_color(dpy, b->colormap, "#000000", &b->unfocused)) b->unfocused = BlackPixel(dpy, screen);
	}
}
static void borders_free(Borders *b, Display *dpy) {
	XFreeColors(dpy, b->colormap, (unsigned long[]){ b->focused, b->unfocused }, 2, 0);
	b->focused = b->unfocused = 0;
}
static int borders_set(Borders *b, Display *dpy, const char *focused, const char *unfocused) {
	unsigned long nf = 0, nu = 0;
	if (!alloc_color(dpy, b->colormap, focused, &nf)) return -1;
	if (!alloc_color(dpy, b->colormap, unfocused, &nu)) { XFreeColors(dpy, b->colormap, &nf, 1, 0); return -1; }
	borders_free(b, dpy);
	b->focused = nf; b->unfocused = nu;
	return 0;
}
static void borders_color(const Borders *b, Display *dpy, Window w, int focused, int argb) {
	unsigned long pixel = focused ? b->focused : b->unfocused;
	if (argb) pixel |= 0xff000000UL;
	XSetWindowBorder(dpy, w, pixel);
}
static void ipc_flush_client(IpcClient *client);
static void ipc_close_client(IpcClient *client);
static void setflags(int fd) {
	int flags = fcntl(fd, F_GETFL, 0);
	if (flags >= 0) (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	flags = fcntl(fd, F_GETFD, 0);
	if (flags >= 0) (void)fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}
static void queue_output(IpcClient *client, const char *text) {
	size_t len = strlen(text);
	if (client->output_off > 0) {
		size_t pending = client->output_len - client->output_off;
		memmove(client->output, client->output + client->output_off, pending);
		client->output_len = pending;
		client->output_off = 0;
	}
	if (client->output_len + len > IPC_OUTPUT_CAP) { client->closing = 1; return; }
	memcpy(client->output + client->output_len, text, len);
	client->output_len += len;
}
static int ipc_init(Ipc *ipc, const char *path) {
	struct sockaddr_un addr; struct stat st; int fd;
	memset(ipc, 0, sizeof(*ipc));
	ipc->listen_fd = -1;
	for (int i = 0; i < IPC_MAX_CLIENTS; i++) ipc->clients[i].fd = -1;
	if (!path || strlen(path) >= sizeof(addr.sun_path)) { errno = ENAMETOOLONG; return -1; }
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	memcpy(addr.sun_path, path, strlen(path) + 1);
	if (lstat(path, &st) == 0) {
		int probe, alive;
		if (!S_ISSOCK(st.st_mode) || st.st_uid != getuid()) return -1;
		probe = socket(AF_UNIX, SOCK_STREAM, 0);
		if (probe < 0) return -1;
		alive = connect(probe, (struct sockaddr *)&addr, sizeof(addr)) == 0;
		close(probe);
		if (alive) { errno = EADDRINUSE; return -1; }
		if (unlink(path) < 0) return -1;
	} else if (errno != ENOENT) return -1;
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return -1;
	setflags(fd);
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
	if (listen(fd, 8) < 0) { close(fd); unlink(path); return -1; }
	(void)chmod(path, 0600);
	ipc->listen_fd = fd;
	return 0;
}
static void ipc_cleanup(Ipc *ipc, const char *path) {
	int owned = ipc->listen_fd >= 0;
	for (int i = 0; i < IPC_MAX_CLIENTS; i++) ipc_close_client(&ipc->clients[i]);
	if (ipc->listen_fd >= 0) { close(ipc->listen_fd); ipc->listen_fd = -1; }
	if (owned && path) unlink(path);
}
static void ipc_accept(Ipc *ipc) {
	for (;;) {
		int fd = accept(ipc->listen_fd, NULL, NULL);
		if (fd < 0) { if (errno == EINTR) continue; return; }
		setflags(fd);
		int slot = -1;
		for (int i = 0; i < IPC_MAX_CLIENTS; i++)
			if (ipc->clients[i].fd < 0) { slot = i; break; }
		if (slot < 0) { close(fd); continue; }
		memset(&ipc->clients[slot], 0, sizeof(ipc->clients[slot]));
		ipc->clients[slot].fd = fd;
	}
}
static void ipc_read_client(IpcClient *client, IpcCmdFn command) {
	if (client->fd < 0) return;
	ssize_t n = read(client->fd, client->input + client->input_len, IPC_INPUT_CAP - 1 - client->input_len);
	if (n > 0) {
		size_t used = client->input_len + (size_t)n, consumed = 0;
		client->input_len = used;
		while (consumed < used) {
			char *start = client->input + consumed;
			char *newline = memchr(start, '\n', used - consumed);
			char reply[256];
			if (!newline) break;
			*newline = '\0';
			if (newline > start && newline[-1] == '\r') newline[-1] = '\0';
			consumed = (size_t)(newline - client->input) + 1;
			if (start[0] == '\0') continue;
			reply[0] = '\0';
			command(start, reply, sizeof(reply));
			if (reply[0] != '\0') queue_output(client, reply);
		}
		if (consumed > 0) {
			memmove(client->input, client->input + consumed, used - consumed);
			client->input_len = used - consumed;
		}
		if (client->input_len == IPC_INPUT_CAP - 1) {
			queue_output(client, "error: command too long\n");
			client->input_len = 0;
		}
	} else if (n == 0) client->closing = 1;
	else if (errno != EAGAIN && errno != EINTR) client->closing = 1;
	ipc_flush_client(client);
}
static void ipc_flush_client(IpcClient *client) {
	while (client->fd >= 0 && client->output_off < client->output_len) {
		ssize_t n = write(client->fd, client->output + client->output_off, client->output_len - client->output_off);
		if (n > 0) client->output_off += (size_t)n;
		else if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
		else { client->closing = 1; return; }
	}
	if (client->output_off == client->output_len) client->output_off = client->output_len = 0;
}
static void ipc_close_client(IpcClient *client) {
	if (client->fd >= 0) close(client->fd);
	client->fd = -1;
	client->input_len = client->output_len = client->output_off = 0;
	client->closing = 0;
}
static int ipc_has_output(const IpcClient *client) {
	return client->output_off < client->output_len;
}
#define CLEANMASK(m) ((m) & ~(LockMask|Mod2Mask))
#define LENGTH(x) (sizeof(x)/sizeof((x)[0]))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,lo,hi) MIN(MAX((v),(lo)),(hi))
#define ABS(x) ((x) < 0 ? -(x) : (x))
#define CLOSE_TIMEOUT_MS 2000
#define WORKSPACES 9

typedef union { int i; const char **v; } Arg;
typedef struct Client Client;
struct Client {
	int x, y, w, h, oldx, oldy, oldw, oldh, bw;
	int tag, mon, vw, ord, ignore_unmap, hidden;
	int isfloating, isfullscreen, oldfloating, argb;
	long close_deadline, saved[10];
	int savedok;
	Window win;
	char name[128];
	Client *next;
};
typedef struct {
	int x, y, w, h, wx, wy, ww, wh;
	int tag, layout;
	float mfact;
	Client *clients, *sel, *tagssel[9];
	Window barwin;
	Pixmap pix;
	GC gc;
	int barmapped, tagx[9], tagw[9], modex, modew;
} Monitor;
typedef struct {
	unsigned int mod;
	KeySym keysym;
	void (*func)(const Arg *);
	Arg arg;
} Key;

static void spawncmd(const Arg *), killclient(const Arg *), quitwm(const Arg *),
	reloadwm(const Arg *), focusdir(const Arg *), focusnext(const Arg *), movewindir(const Arg *),
	resizewin(const Arg *), togglefloating(const Arg *), togglefullscreen(const Arg *),
	togglebar(const Arg *), togglelayout(const Arg *), focusmon(const Arg *), tagmon(const Arg *),
	view(const Arg *), tag(const Arg *);

#include "config.h"

static Display *dpy;
static Window root, wmcheckwin;
static int screen, sw, sh;
static volatile sig_atomic_t running = 1;
static int reloading, scanning;
static int nmons, selmon;
static Atoms atoms;
static Borders borders;
static Ipc ipc;
static const char *ipc_path;
static Monitor *mons;
static Cursor defcurs;
static XftFont *xfont;
static int bar_h, showbar = 1, statusdirty = 1, usebar;
static char extstatus[128];
static XftColor barbg_c, barfg_c, selbg_c, selfg_c, status_c, occ_c;
static XftColor *barcols[] = { &barbg_c, &barfg_c, &selbg_c, &selfg_c, &status_c, &occ_c };

static void ipccmd(char *line, char *reply, size_t reply_size);
static void killwin(Client *c);
static void handle(XEvent *e);
static void drawbars(void);

static void die(const char *s) { fprintf(stderr, "lswm: %s\n", s); exit(1); }
static void *ecalloc(size_t n, size_t s) {
	void *p = calloc(n, s);
	if (!p) die("calloc failed");
	return p;
}
static long now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}
static int isfocused(const Client *c) {
	return c && c->mon == selmon && mons[c->mon].sel == c;
}
static void setborder(Client *c, int focused) {
	int width = c->isfullscreen ? 0 : (int)borders.width;
	if (c->bw != width) {
		c->bw = width;
		XSetWindowBorderWidth(dpy, c->win, (unsigned int)width);
	}
	if (width > 0) borders_color(&borders, dpy, c->win, focused, c->argb);
}
static void saveclientstate(Client *c) {
	long d[10];
	int ord = c->ord;
	if (!scanning) {
		ord = 0;
		for (Client *q = mons[c->mon].clients; q && q != c; q = q->next) ord++;
		c->ord = ord;
	}
	d[0] = c->mon; d[1] = c->tag;
	if (c->isfullscreen) {
		d[2] = c->oldx; d[3] = c->oldy; d[4] = c->oldw; d[5] = c->oldh;
		d[6] = c->oldfloating;
	} else {
		d[2] = c->x; d[3] = c->y; d[4] = c->w; d[5] = c->h;
		d[6] = c->isfloating;
	}
	d[7] = c->isfullscreen;
	d[8] = c->vw >= 40 && c->vw <= 250 ? c->vw : 100;
	d[9] = ord;
	if (c->savedok && !memcmp(c->saved, d, sizeof(d))) return;
	memcpy(c->saved, d, sizeof(d));
	c->savedok = 1;
	atoms_set_cardinals(dpy, c->win, atoms.net[NetLSWMState], d, 10);
}
static int readclientstate(Window w, long *d) {
	unsigned char *p = NULL;
	unsigned long n = 0, sn;
	int format = 0;
	memset(d, 0, 10 * sizeof(long));
	d[8] = 100;
	if (!atoms_get(dpy, w, atoms.net[NetLSWMState], XA_CARDINAL, &p, &n, &format) || format != 32 || n < 8) {
		if (p) XFree(p);
		return 0;
	}
	sn = n < 10 ? n : 10;
	memcpy(d, p, (size_t)sn * sizeof(long));
	XFree(p);
	return 1;
}
static void savetags(void) {
	static long cache[51];
	static int cachelen;
	long d[51];
	int n, i;
	if (nmons < 1 || nmons > 16) return;
	n = 3 + 3 * nmons;
	d[0] = nmons; d[1] = selmon; d[2] = showbar;
	for (i = 0; i < nmons; i++) {
		float f = mons[i].mfact;
		uint32_t bits;
		d[3 + i] = mons[i].tag;
		memcpy(&bits, &f, sizeof(bits));
		d[3 + nmons + i] = (long)bits;
		d[3 + 2 * nmons + i] = mons[i].layout;
	}
	if (n == cachelen && !memcmp(d, cache, (size_t)n * sizeof(long))) return;
	memcpy(cache, d, (size_t)n * sizeof(long));
	cachelen = n;
	atoms_set_cardinals(dpy, root, atoms.net[NetLSWMTags], d, n);
}
static void loadtags(void) {
	unsigned char *p = NULL;
	unsigned long n = 0;
	int format = 0, i, sn;
	long d[51];
	if (!mons || nmons < 1) return;
	if (!atoms_get(dpy, root, atoms.net[NetLSWMTags], XA_CARDINAL, &p, &n, &format) || format != 32 || n < 3) {
		if (p) XFree(p);
		return;
	}
	sn = (int)n < 51 ? (int)n : 51;
	memcpy(d, p, (size_t)sn * sizeof(long));
	XFree(p);
	if (d[0] < 1 || d[0] > 16 || sn < 3 + 2 * (int)d[0]) return;
	selmon = (int)d[1];
	if (selmon < 0) selmon = 0;
	if (selmon > nmons - 1) selmon = nmons - 1;
	showbar = usebar && d[2] ? 1 : 0;
	for (i = 0; i < (int)d[0] && i < nmons; i++) {
		float f;
		uint32_t bits = (uint32_t)d[3 + (int)d[0] + i];
		if (d[3 + i] >= 0 && d[3 + i] <= 8) mons[i].tag = (int)d[3 + i];
		memcpy(&f, &bits, sizeof(f));
		if (f >= 0.1f && f <= 0.9f) mons[i].mfact = f;
		if (sn >= 3 + 3 * (int)d[0] && (d[3 + 2 * (int)d[0] + i] == 0 || d[3 + 2 * (int)d[0] + i] == 1))
			mons[i].layout = (int)d[3 + 2 * (int)d[0] + i];
	}
}
static Client *wintoclient(Window w) {
	for (int i = 0; i < nmons; i++)
		for (Client *c = mons[i].clients; c; c = c->next)
			if (c->win == w) return c;
	return NULL;
}
static Monitor *cmon(Client *c) { return &mons[c->mon]; }
static int visible(Client *c, Monitor *m) {
	return c->mon == (int)(m - mons) && c->tag == m->tag;
}
static void hideclient(Client *c) {
	if (c->hidden) return;
	c->hidden = 1;
	c->ignore_unmap++;
	XUnmapWindow(dpy, c->win);
	icccm_set_wm_state(dpy, c->win, &atoms, IconicState);
}
static void attach(Client *c) {
	Monitor *m = cmon(c);
	c->next = m->clients; m->clients = c;
}
static void detach(Client *c) {
	Monitor *m = cmon(c); Client **tc;
	for (tc = &m->clients; *tc && *tc != c; tc = &(*tc)->next) {}
	if (*tc) *tc = c->next;
	c->next = NULL;
}
static void sendconfigure(Client *c) {
	XConfigureEvent ce = {0};
	ce.type = ConfigureNotify; ce.display = dpy;
	ce.event = c->win; ce.window = c->win;
	ce.x = c->x; ce.y = c->y; ce.width = c->w; ce.height = c->h;
	ce.border_width = c->bw;
	XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}
static void applysizehints(Client *c, int *w, int *h) {
	XSizeHints hint; long msize;
	int basew = 0, baseh = 0, minw = 10, minh = 10, maxw = 0, maxh = 0, incw = 0, inch = 0;
	if (XGetWMNormalHints(dpy, c->win, &hint, &msize)) {
		if (hint.flags & PBaseSize) { basew = hint.base_width; baseh = hint.base_height; }
		else if (hint.flags & PMinSize) { basew = hint.min_width; baseh = hint.min_height; }
		if (hint.flags & PMinSize) { minw = hint.min_width; minh = hint.min_height; }
		else if (hint.flags & PBaseSize) { minw = hint.base_width; minh = hint.base_height; }
		if (hint.flags & PMaxSize) { maxw = hint.max_width; maxh = hint.max_height; }
		if (hint.flags & PResizeInc) { incw = hint.width_inc; inch = hint.height_inc; }
	}
	if (minw <= 0) minw = 10;
	if (minh <= 0) minh = 10;
	*w = CLAMP(*w, minw, maxw > 0 ? maxw : *w);
	*h = CLAMP(*h, minh, maxh > 0 ? maxh : *h);
	if (incw > 0 && *w > basew) *w = basew + ((*w - basew) / incw) * incw;
	if (inch > 0 && *h > baseh) *h = baseh + ((*h - baseh) / inch) * inch;
	if (*w < 10) *w = 10;
	if (*h < 10) *h = 10;
}
static void cututf8(char *s) {
	size_t len = strlen(s), i = len;
	while (i > 0 && ((unsigned char)s[i-1] & 0xC0) == 0x80) i--;
	if (i == 0) return;
	unsigned char c = (unsigned char)s[i-1];
	int need = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
	if (len - (i - 1) < (size_t)need) s[i-1] = '\0';
}
static void updateclientlist(void) {
	int n = 0;
	for (int i = 0; i < nmons; i++)
		for (Client *c = mons[i].clients; c; c = c->next) n++;
	Window wins[n > 0 ? n : 1];
	int k = 0;
	for (int i = 0; i < nmons; i++)
		for (Client *c = mons[i].clients; c; c = c->next) wins[k++] = c->win;
	ewmh_set_client_list(dpy, root, &atoms, wins, (size_t)k);
}
static void focus(Client *c) {
	Monitor *m = &mons[selmon];
	if (c && !visible(c, m)) c = NULL;
	if (!c && m->tagssel[m->tag] && visible(m->tagssel[m->tag], m)) c = m->tagssel[m->tag];
	if (!c && m->sel && visible(m->sel, m)) c = m->sel;
	if (!c) for (c = m->clients; c && !visible(c, m); c = c->next) {}
	if (m->sel && m->sel != c) setborder(m->sel, 0);
	m->sel = c;
	if (c) {
		m->tagssel[c->tag] = c;
		setborder(c, 1);
		XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
		ewmh_set_active_window(dpy, root, &atoms, c->win);
		if (has_protocol(dpy, c->win, &atoms, atoms.wm[WmTakeFocus]))
			send_protocol(dpy, c->win, &atoms, atoms.wm[WmTakeFocus]);
		if (c->isfloating || c->isfullscreen) XRaiseWindow(dpy, c->win);
		else if (m->layout == 1) {
			XRaiseWindow(dpy, c->win);
			for (Client *r = m->clients; r; r = r->next)
				if (visible(r, m) && (r->isfloating || r->isfullscreen)) XRaiseWindow(dpy, r->win);
		}
	} else {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		ewmh_set_active_window(dpy, root, &atoms, None);
	}
	atoms_set_cardinal(dpy, root, atoms.net[NetCurrentDesktop], mons[selmon].tag);
	drawbars();
}
static void resizeclient(Client *c, int x, int y, int w, int h) {
	Monitor *m = cmon(c);
	int bw2 = 2 * (int)borders.width, bw, bwchanged;
	if (c->isfullscreen) {
		x = m->x; y = m->y; w = m->w; h = m->h;
	} else if (c->isfloating) {
		int maxw = MAX(m->ww - bw2, 1);
		int maxh = MAX(m->wh - bw2, 1);
		applysizehints(c, &w, &h);
		if (w > maxw) w = maxw;
		if (h > maxh) h = maxh;
		if (w < 80 && maxw >= 80) w = 80;
		if (h < 50 && maxh >= 50) h = 50;
		x = CLAMP(x, m->wx, MAX(m->wx, m->wx + m->ww - bw2 - w));
		y = CLAMP(y, m->wy, MAX(m->wy, m->wy + m->wh - bw2 - h));
	} else {
		w = MAX(w, 1); h = MAX(h, 1);
	}
	bw = c->isfullscreen ? 0 : (int)borders.width;
	bwchanged = c->bw != bw;
	if (bwchanged) {
		c->bw = bw;
		XSetWindowBorderWidth(dpy, c->win, (unsigned int)bw);
	}
	if (bw > 0) borders_color(&borders, dpy, c->win, isfocused(c), c->argb);
	if (!bwchanged && c->x == x && c->y == y && c->w == w && c->h == h) return;
	c->x = x; c->y = y; c->w = w; c->h = h;
	XMoveResizeWindow(dpy, c->win, x, y, (unsigned int)w, (unsigned int)h);
	saveclientstate(c);
}
static void floatcenter(Client *c, int w, int h) {
	Monitor *m = cmon(c);
	int bw2 = 2 * (int)borders.width;
	int maxw = MAX(m->ww - bw2, 1), maxh = MAX(m->wh - bw2, 1);
	applysizehints(c, &w, &h);
	if (w > maxw) w = maxw;
	if (h > maxh) h = maxh;
	if (w < 80 && maxw >= 80) w = 80;
	if (h < 50 && maxh >= 50) h = 50;
	resizeclient(c, CLAMP(m->wx + (m->ww - w - bw2) / 2, m->wx, m->wx + m->ww - bw2 - w),
	             CLAMP(m->wy + (m->wh - h - bw2) / 2, m->wy, m->wy + m->wh - bw2 - h), w, h);
}
static void arrange(Monitor *m) {
	unsigned int n = 0, i = 0;
	int oh = (int)gappoh, ih = (int)gappih, bw = (int)borders.width;
	int mw, sy, avail, rem, sumw = 0;
	for (Client *c = m->clients; c; c = c->next) {
		if (!visible(c, m) || c->isfloating || c->isfullscreen) continue;
		if (n > 0) sumw += (c->vw >= 40 && c->vw <= 250) ? c->vw : 100;
		n++;
	}
	if (!n) return;
	if (m->layout == 1) {
		int cw = m->ww - 2*oh - 2*bw, ch = m->wh - 2*oh - 2*bw;
		for (Client *c = m->clients; c; c = c->next)
			if (visible(c, m) && !c->isfloating && !c->isfullscreen)
				resizeclient(c, m->wx + oh, m->wy + oh, MAX(cw, 1), MAX(ch, 1));
		if (m->sel && visible(m->sel, m) && !m->sel->isfloating && !m->sel->isfullscreen)
			XRaiseWindow(dpy, m->sel->win);
		for (Client *r = m->clients; r; r = r->next)
			if (visible(r, m) && (r->isfloating || r->isfullscreen)) XRaiseWindow(dpy, r->win);
		return;
	}
	mw = n > 1 ? (int)(m->ww * m->mfact) : m->ww;
	sy = m->wy + oh;
	avail = m->wh - 2 * oh;
	rem = (int)n - 1;
	for (Client *c = m->clients; c; c = c->next) {
		if (!visible(c, m) || c->isfloating || c->isfullscreen) continue;
		if (i == 0) {
			int cw = ((n == 1 ? m->ww - 2*oh : mw - oh) - 2*bw);
			int ch = m->wh - 2*oh - 2*bw;
			resizeclient(c, m->wx + oh, m->wy + oh, MAX(cw, 1), MAX(ch, 1));
		} else {
			int vw = (c->vw >= 40 && c->vw <= 250) ? c->vw : 100;
			int slot = (rem == 1 || sumw <= 0) ? avail : (avail - (rem - 1) * ih) * vw / sumw;
			int cw = m->ww - mw - ih - oh - 2*bw;
			if (slot < 1) slot = 1;
			resizeclient(c, m->wx + mw + ih, sy, MAX(cw, 1), MAX(slot - 2*bw, 1));
			sy += slot + ih; avail -= slot + ih; rem--; sumw -= vw;
		}
		i++;
	}
}
static void arrangemons(void) { for (int i = 0; i < nmons; i++) arrange(&mons[i]); }
static void showhide(Monitor *m) {
	for (Client *c = m->clients; c; c = c->next) {
		if (!visible(c, m)) { hideclient(c); continue; }
		if (c->hidden) {
			c->hidden = 0;
			setborder(c, isfocused(c));
			XMapWindow(dpy, c->win);
			icccm_set_wm_state(dpy, c->win, &atoms, NormalState);
			if (c->isfloating || c->isfullscreen) XRaiseWindow(dpy, c->win);
		}
		if (c->isfullscreen) {
			resizeclient(c, m->x, m->y, m->w, m->h);
			XRaiseWindow(dpy, c->win);
		} else if (c->isfloating) {
			resizeclient(c, c->x, c->y, c->w, c->h);
		}
	}
}
static void showhideall(void) { for (int i = 0; i < nmons; i++) showhide(&mons[i]); }
static int wintomon(void) {
	int x, y, di; unsigned int du; Window dw;
	if (XQueryPointer(dpy, root, &dw, &dw, &x, &y, &di, &di, &du))
		for (int i = 0; i < nmons; i++)
			if (x >= mons[i].wx && x < mons[i].wx + mons[i].ww &&
			    y >= mons[i].wy && y < mons[i].wy + mons[i].wh) return i;
	return selmon;
}
static void allocxft(XftColor *c, const char *name) {
	memset(c, 0, sizeof(*c));
	if (XftColorAllocName(dpy, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen), name, c)) return;
	memset(c, 0, sizeof(*c));
	XftColorAllocName(dpy, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen), "#ffffff", c);
}
static int textw(const char *s) {
	XGlyphInfo e;
	XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)s, (int)strlen(s), &e);
	return (int)e.xOff;
}
static void drawtext(XftDraw *dr, XftColor *fg, int x, int y, const char *s) {
	XftDrawStringUtf8(dr, fg, xfont, x, y, (const XftChar8 *)s, (int)strlen(s));
}
static void copytitle(Client *c, Atom prop) {
	char **list = NULL;
	XTextProperty tp;
	int n = 0, ok = 0;
	if (!XGetTextProperty(dpy, c->win, &tp, prop) || !tp.value) return;
	if (tp.encoding == atoms.utf8 || tp.encoding == XA_STRING) {
		strncpy(c->name, (char *)tp.value, sizeof(c->name) - 1);
	} else if (XmbTextPropertyToTextList(dpy, &tp, &list, &n) == Success) {
		ok = 1;
		if (list && n > 0 && *list) strncpy(c->name, list[0], sizeof(c->name) - 1);
	}
	if (ok && list) XFreeStringList(list);
	XFree(tp.value);
}
static void updatetitle(Client *c) {
	c->name[0] = '\0';
	copytitle(c, atoms.net[NetWMName]);
	if (!c->name[0]) copytitle(c, XA_WM_NAME);
	c->name[sizeof(c->name) - 1] = '\0';
	cututf8(c->name);
	if (!c->name[0]) strncpy(c->name, "lswm", sizeof(c->name) - 1);
}
static void refreshstatus(void) {
	XTextProperty tp;
	if (!statusdirty) return;
	statusdirty = 0;
	extstatus[0] = '\0';
	if (XGetWMName(dpy, root, &tp) && tp.value) {
		if ((tp.encoding == XA_STRING || tp.encoding == atoms.utf8) && tp.nitems > 0) {
			size_t n = (size_t)tp.nitems;
			if (n > sizeof(extstatus) - 1) n = sizeof(extstatus) - 1;
			memcpy(extstatus, tp.value, n);
			extstatus[n] = '\0';
			extstatus[strcspn(extstatus, "\r\n")] = '\0';
			cututf8(extstatus);
		}
		XFree(tp.value);
	}
}
static void drawbar(Monitor *m, const char *status) {
	Window win = m->barwin;
	int W, H, x = 0, base, occmask = 0;
	Client *c;
	if (!xfont || !win || !m->pix) return;
	W = m->w; H = bar_h;
	if (W <= 0 || H <= 0) return;
	XftDraw *dr = XftDrawCreate(dpy, m->pix, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen));
	if (!dr) return;
	base = (int)barpad + xfont->ascent;
	m->modex = m->modew = 0;
	XftDrawRect(dr, &barbg_c, 0, 0, (unsigned int)W, (unsigned int)H);
	for (Client *cl = m->clients; cl; cl = cl->next) occmask |= 1 << cl->tag;
	for (int i = 0; i < 9; i++) {
		int gw = textw(tagicons[i]);
		int tw = gw + 2 * (int)barpad;
		int oh = H < 2 ? H : 2;
		if (tw < H) tw = H;
		m->tagx[i] = x; m->tagw[i] = tw;
		if (i == m->tag) XftDrawRect(dr, &selbg_c, x, 0, (unsigned int)tw, (unsigned int)H);
		else if ((occmask >> i & 1) && oh > 0) XftDrawRect(dr, &occ_c, x, bartop ? 0 : H - oh, (unsigned int)tw, (unsigned int)oh);
		drawtext(dr, i == m->tag ? &selfg_c : &barfg_c, x + (tw - gw) / 2, base, tagicons[i]);
		x += tw;
	}
	c = (m->sel && m->sel->mon == (int)(m - mons) && visible(m->sel, m)) ? m->sel : NULL;
	{
		const char *mi = (c && c->isfloating) ? icon_float : (m->layout == 1 ? icon_mono : icon_tile);
		int mw = textw(mi) + 2 * (int)barpad;
		m->modex = x; m->modew = mw;
		XftDrawRect(dr, &selbg_c, x, 0, (unsigned int)mw, (unsigned int)H);
		drawtext(dr, &selfg_c, x + (int)barpad, base, mi);
		x += mw;
	}
	{
		const char *st = status[0] ? status : "lswm";
		int swid = textw(st);
		int avail = W - x - swid - 2 * (int)barpad;
		if (c && avail > 0) {
			char title[128];
			strncpy(title, c->name, sizeof(title) - 1);
			title[sizeof(title) - 1] = '\0';
			while (title[0] && textw(title) > avail) {
				int len = (int)strlen(title) - 1;
				while (len > 0 && ((unsigned char)title[len] & 0xC0) == 0x80) len--;
				title[len] = '\0';
			}
			drawtext(dr, &status_c, x + (int)barpad, base, title);
		}
		{
			const char *sp = st;
			int maxw = MAX(W - x - (int)barpad, 0);
			while (sp[0] && textw(sp) > maxw) { sp++; while ((*sp & 0xC0) == 0x80) sp++; }
			drawtext(dr, &status_c, W - textw(sp) - (int)barpad, base, sp);
		}
	}
	{ int bl = (int)barborder < H ? (int)barborder : H;
	  if (bl > 0) XftDrawRect(dr, &selbg_c, 0, bartop ? H - bl : 0, (unsigned int)W, (unsigned int)bl); }
	XCopyArea(dpy, m->pix, win, m->gc, 0, 0, (unsigned int)W, (unsigned int)H, 0, 0);
	XftDrawDestroy(dr);
}
static int hasfullscreen(Monitor *m) {
	for (Client *cl = m->clients; cl; cl = cl->next)
		if (cl->isfullscreen && visible(cl, m)) return 1;
	return 0;
}
static void drawbars(void) {
	if (!xfont) return;
	refreshstatus();
	savetags();
	for (int i = 0; i < nmons; i++) {
		Monitor *m = &mons[i];
		int want;
		if (!m->barwin) continue;
		want = usebar && showbar && !hasfullscreen(m);
		if (want != m->barmapped) {
			m->barmapped = want;
			if (want) { XMapWindow(dpy, m->barwin); XLowerWindow(dpy, m->barwin); }
			else XUnmapWindow(dpy, m->barwin);
		}
		if (want) drawbar(m, extstatus);
	}
}
static void createbars(void) {
	if (!xfont || !usebar) return;
	refreshstatus();
	for (int i = 0; i < nmons; i++) {
		Monitor *m = &mons[i];
		XSetWindowAttributes wa = {0};
		int y = bartop ? m->y : m->y + m->h - bar_h;
		if (m->pix) XFreePixmap(dpy, m->pix);
		if (m->gc) XFreeGC(dpy, m->gc);
		if (m->barwin) XDestroyWindow(dpy, m->barwin);
		m->pix = None; m->gc = None; m->barwin = None;
		wa.override_redirect = True;
		wa.event_mask = ExposureMask | ButtonPressMask;
		wa.background_pixel = barbg_c.pixel;
		m->barwin = XCreateWindow(dpy, root, m->x, y, (unsigned int)m->w,
		                          (unsigned int)bar_h, 0, CopyFromParent,
		                          InputOutput, CopyFromParent,
		                          CWOverrideRedirect|CWEventMask|CWBackPixel, &wa);
		{
			Atom dock = atoms.net[NetWMWindowTypeDock];
			XClassHint ch = { (char *)"lswm-bar", (char *)"lswm" };
			XChangeProperty(dpy, m->barwin, atoms.net[NetWMWindowType], XA_ATOM, 32,
			                PropModeReplace, (unsigned char *)&dock, 1);
			atoms_set_cardinal(dpy, m->barwin, atoms.net[NetWMWindowOpacity], 0xffffffffL);
			XStoreName(dpy, m->barwin, "lswm-bar");
			XSetClassHint(dpy, m->barwin, &ch);
		}
		m->pix = XCreatePixmap(dpy, m->barwin, (unsigned int)m->w, (unsigned int)bar_h, DefaultDepth(dpy, screen));
		m->gc = XCreateGC(dpy, m->barwin, 0, NULL);
		m->barmapped = 0; m->modex = m->modew = 0;
		drawbar(m, extstatus);
		if (showbar && !hasfullscreen(m)) { m->barmapped = 1; XMapWindow(dpy, m->barwin); XLowerWindow(dpy, m->barwin); }
	}
}
static int span_overlaps(long start, long end, int lo, int hi) {
	if (end < start) return 1;
	return start < (long)hi && end >= (long)lo;
}
static void applystruts(void) {
	Window d1, d2, *wins = NULL; unsigned int num = 0;
	EwmhRect area;
	int uright, ubottom;
	if (nmons < 1) return;
	int *margins = ecalloc((size_t)nmons * 4, sizeof(int));
	int *L = margins, *R = L + nmons, *T = R + nmons, *B = T + nmons;
	for (int i = 0; i < nmons; i++) {
		mons[i].wx = mons[i].x; mons[i].wy = mons[i].y;
		mons[i].ww = mons[i].w; mons[i].wh = mons[i].h;
	}
	if (XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
		for (unsigned int i = 0; i < num; i++) {
			XWindowAttributes wa;
			EwmhStrut s;
			if (!atoms_has(dpy, wins[i], atoms.net[NetWMWindowType], atoms.net[NetWMWindowTypeDock])) continue;
			if (!XGetWindowAttributes(dpy, wins[i], &wa) || wa.map_state != IsViewable) continue;
			if (!ewmh_get_strut(dpy, wins[i], &atoms, &s)) continue;
			for (int mi = 0; mi < nmons; mi++) {
				Monitor *m = &mons[mi];
				if (s.left > 0 && m->x == 0 &&
				    span_overlaps(s.left_start_y, s.left_end_y, m->y, m->y + m->h))
					L[mi] = MAX(L[mi], (int)MIN(MAX(s.left, 0L), (long)m->w));
				if (s.right > 0 && m->x + m->w == sw &&
				    span_overlaps(s.right_start_y, s.right_end_y, m->y, m->y + m->h))
					R[mi] = MAX(R[mi], (int)MIN(MAX(s.right, 0L), (long)m->w));
				if (s.top > 0 && m->y == 0 &&
				    span_overlaps(s.top_start_x, s.top_end_x, m->x, m->x + m->w))
					T[mi] = MAX(T[mi], (int)MIN(MAX(s.top, 0L), (long)m->h));
				if (s.bottom > 0 && m->y + m->h == sh &&
				    span_overlaps(s.bottom_start_x, s.bottom_end_x, m->x, m->x + m->w))
					B[mi] = MAX(B[mi], (int)MIN(MAX(s.bottom, 0L), (long)m->h));
			}
		}
		if (wins) XFree(wins);
	}
	for (int mi = 0; mi < nmons; mi++) {
		Monitor *m = &mons[mi];
		m->wx = m->x + MAX(L[mi], 0);
		m->wy = m->y + MAX(T[mi], 0);
		m->ww = MAX(m->w - MAX(L[mi], 0) - MAX(R[mi], 0), 100);
		m->wh = MAX(m->h - MAX(T[mi], 0) - MAX(B[mi], 0), 100);
	}
	free(margins);
	if (usebar && showbar) {
		for (int i = 0; i < nmons; i++) {
			if (bartop) mons[i].wy += bar_h;
			mons[i].wh -= bar_h;
			if (mons[i].wh < 100) mons[i].wh = 100;
		}
	}
	area.x = mons[0].wx; area.y = mons[0].wy;
	uright = mons[0].wx + mons[0].ww;
	ubottom = mons[0].wy + mons[0].wh;
	for (int i = 1; i < nmons; i++) {
		area.x = MIN(area.x, mons[i].wx);
		area.y = MIN(area.y, mons[i].wy);
		uright = MAX(uright, mons[i].wx + mons[i].ww);
		ubottom = MAX(ubottom, mons[i].wy + mons[i].wh);
	}
	area.width = uright - area.x;
	area.height = ubottom - area.y;
	{
		long v[WORKSPACES * 4];
		for (int i = 0; i < WORKSPACES; i++) {
			v[i*4+0] = area.x; v[i*4+1] = area.y;
			v[i*4+2] = area.width; v[i*4+3] = area.height;
		}
		atoms_set_cardinals(dpy, root, atoms.net[NetWorkarea], v, WORKSPACES * 4);
	}
}
static void updategeom(void) {
	XineramaScreenInfo *info = NULL; int n = 0;
	if (XineramaIsActive(dpy)) info = XineramaQueryScreens(dpy, &n);
	Monitor *old = mons; int oldn = nmons;
	struct { int x, y, w, h; } *scr = ecalloc((size_t)(n > 0 ? n : 1), sizeof(*scr));
	int cnt = 0;
	if (info) {
		for (int i = 0; i < n; i++) {
			int x = info[i].x_org, y = info[i].y_org, w = info[i].width, h = info[i].height;
			if (w <= 0 || h <= 0) continue;
			if (x < 0) { w += x; x = 0; }
			if (y < 0) { h += y; y = 0; }
			if (x + w > sw) w = sw - x;
			if (y + h > sh) h = sh - y;
			if (w <= 0 || h <= 0) continue;
			int dup = 0;
			for (int j = 0; j < cnt; j++)
				if (scr[j].x == x && scr[j].y == y && scr[j].w == w && scr[j].h == h) dup = 1;
			if (dup) continue;
			scr[cnt].x = x; scr[cnt].y = y; scr[cnt].w = w; scr[cnt].h = h;
			cnt++;
		}
		XFree(info);
	}
	if (cnt == 0) { scr[0].x = scr[0].y = 0; scr[0].w = sw; scr[0].h = sh; cnt = 1; }
	Monitor *nm = ecalloc((size_t)cnt, sizeof(Monitor));
	int used[oldn > 0 ? oldn : 1];
	memset(used, 0, sizeof(used));
	for (int i = 0; i < cnt; i++) {
		Monitor *m = &nm[i], *o = NULL;
		int bj = -1;
		long ba = 0, bd = 0;
		for (int j = 0; old && j < oldn; j++) {
			int ow, oh;
			if (used[j]) continue;
			ow = MIN(scr[i].x + scr[i].w, old[j].x + old[j].w) - MAX(scr[i].x, old[j].x);
			oh = MIN(scr[i].y + scr[i].h, old[j].y + old[j].h) - MAX(scr[i].y, old[j].y);
			if (ow > 0 && oh > 0 && (long)ow * oh > ba) { ba = (long)ow * oh; bj = j; }
		}
		if (bj < 0) for (int j = 0; old && j < oldn; j++) {
			long dx, dy, dist;
			if (used[j]) continue;
			dx = (long)(old[j].x + old[j].w / 2) - (scr[i].x + scr[i].w / 2);
			dy = (long)(old[j].y + old[j].h / 2) - (scr[i].y + scr[i].h / 2);
			dist = dx * dx + dy * dy;
			if (bj < 0 || dist < bd) { bd = dist; bj = j; }
		}
		if (bj >= 0) { used[bj] = 1; o = &old[bj]; }
		m->x = m->wx = scr[i].x; m->y = m->wy = scr[i].y;
		m->w = m->ww = scr[i].w; m->h = m->wh = scr[i].h;
		m->tag = o ? o->tag : 0;
		m->layout = o ? o->layout : 0;
		m->mfact = o ? o->mfact : mfact;
		m->clients = o ? o->clients : NULL;
		m->sel = o ? o->sel : NULL;
		m->barwin = o ? o->barwin : None;
		m->pix = o ? o->pix : None;
		m->gc = o ? o->gc : None;
		if (o) memcpy(m->tagssel, o->tagssel, sizeof(m->tagssel));
	}
	free(scr);
	if (selmon >= cnt) selmon = cnt - 1;
	if (selmon < 0) selmon = 0;
	int migrated = 0;
	for (int j = 0; old && j < oldn; j++) {
		Client *c;
		if (used[j]) continue;
		if (old[j].barwin) XDestroyWindow(dpy, old[j].barwin);
		if (old[j].pix) XFreePixmap(dpy, old[j].pix);
		if (old[j].gc) XFreeGC(dpy, old[j].gc);
		c = old[j].clients;
		while (c) {
			Client *nx = c->next;
			c->mon = selmon; c->tag = nm[selmon].tag;
			c->next = nm[selmon].clients; nm[selmon].clients = c;
			migrated = 1;
			c = nx;
		}
	}
	free(old);
	mons = nm; nmons = cnt;
	if (migrated)
		for (Client *c = mons[selmon].clients; c; c = c->next) saveclientstate(c);
	{ static int tagsloaded;
	  if (!tagsloaded) { loadtags(); tagsloaded = 1; } }
	applystruts();
	createbars();
	if (nmons > 0) {
		atoms_set_cardinal(dpy, root, atoms.net[NetCurrentDesktop], mons[selmon].tag);
		updateclientlist();
	}
}
static void grabkeys(void) {
	unsigned int mods[] = { 0, LockMask, Mod2Mask, LockMask|Mod2Mask };
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	for (size_t i = 0; i < LENGTH(keys); i++) {
		KeyCode code = XKeysymToKeycode(dpy, keys[i].keysym);
		if (!code) continue;
		for (int j = 0; j < 4; j++)
			XGrabKey(dpy, code, keys[i].mod | mods[j], root, True,
			         GrabModeAsync, GrabModeAsync);
	}
}
static void setfullscreen(Client *c, int fs) {
	if (fs == c->isfullscreen) return;
	if (fs) {
		c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h;
		c->oldfloating = c->isfloating;
		c->isfullscreen = 1; c->isfloating = 1;
		ewmh_set_fullscreen(dpy, c->win, &atoms, 1);
		resizeclient(c, c->x, c->y, c->w, c->h);
		if (visible(c, cmon(c))) { c->hidden = 0; XRaiseWindow(dpy, c->win); }
	} else {
		c->isfullscreen = 0; c->isfloating = c->oldfloating;
		ewmh_set_fullscreen(dpy, c->win, &atoms, 0);
		resizeclient(c, c->oldx, c->oldy, c->oldw, c->oldh);
	}
	if (!visible(c, cmon(c))) hideclient(c);
	else { c->hidden = 0; setborder(c, isfocused(c)); }
	drawbars();
}
static void manage(Window w, XWindowAttributes *wa) {
	Monitor *m = &mons[selmon];
	if (atoms_has(dpy, w, atoms.net[NetWMWindowType], atoms.net[NetWMWindowTypeDock])) {
		XMapWindow(dpy, w);
		XSelectInput(dpy, w, PropertyChangeMask|StructureNotifyMask);
		applystruts(); arrangemons(); showhideall();
		return;
	}
	if (atoms_has(dpy, w, atoms.net[NetWMWindowType], atoms.net[NetWMWindowTypeDesktop])) {
		XMapWindow(dpy, w);
		XLowerWindow(dpy, w);
		return;
	}
	Client *c = ecalloc(1, sizeof(Client));
	Window trans = None;
	c->win = w;
	c->x = wa->x; c->y = wa->y; c->w = wa->width; c->h = wa->height;
	c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h;
	c->bw = -1;
	c->argb = wa->depth == 32;
	c->vw = 100;
	c->mon = selmon;
	c->tag = m->tag;
	int restored = 0;
	{
		long d[10];
		if (readclientstate(c->win, d)) {
			restored = 1;
			if (d[0] >= 0 && d[0] < nmons) c->mon = (int)d[0];
			if (d[1] >= 0 && d[1] <= 8) c->tag = (int)d[1];
			c->x = c->oldx = (int)d[2];
			c->y = c->oldy = (int)d[3];
			if (d[4] >= 10) c->w = c->oldw = (int)d[4];
			if (d[5] >= 10) c->h = c->oldh = (int)d[5];
			c->isfloating = d[6] ? 1 : 0;
			c->isfullscreen = d[7] ? 1 : 0;
			if (d[8] >= 40 && d[8] <= 250) c->vw = (int)d[8];
			if (d[9] >= 0 && d[9] <= 4096) c->ord = (int)d[9];
			if (c->isfullscreen) { c->oldfloating = c->isfloating; c->isfloating = 1; }
		}
	}
	m = &mons[c->mon];
	updatetitle(c);
	if (c->w < 10) c->w = 400;
	if (c->h < 10) c->h = 300;
	setborder(c, 0);
	XSelectInput(dpy, w, FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
	XGrabButton(dpy, AnyButton, AnyModifier, w, False, ButtonPressMask,
	            GrabModeSync, GrabModeSync, None, None);
	if (!restored && XGetTransientForHint(dpy, w, &trans) && trans) {
		c->isfloating = 1;
		Client *parent = wintoclient(trans);
		if (parent) { c->mon = parent->mon; c->tag = parent->tag; m = &mons[c->mon]; }
	}
	XSizeHints fh;
	long fm;
	int fixed = XGetWMNormalHints(dpy, w, &fh, &fm) && (fh.flags & PMinSize) &&
	            (fh.flags & PMaxSize) && fh.min_width == fh.max_width &&
	            fh.min_height == fh.max_height;
	if (!restored && (fixed ||
	    atoms_has(dpy, w, atoms.net[NetWMWindowType], atoms.net[NetWMWindowTypeDialog])))
		c->isfloating = 1;
	if (atoms_has(dpy, w, atoms.net[NetWMState], atoms.net[NetWMStateFullscreen])) {
		c->isfullscreen = 1; c->isfloating = 1; c->oldfloating = 0;
	}
	attach(c);
	icccm_set_wm_state(dpy, c->win, &atoms, NormalState);
	XMapWindow(dpy, w);
	if (c->isfullscreen && (!restored || visible(c, &mons[c->mon]))) {
		resizeclient(c, c->x, c->y, c->w, c->h);
		XRaiseWindow(dpy, w);
		ewmh_set_fullscreen(dpy, w, &atoms, 1);
	} else if (c->isfloating && restored) {
		if (visible(c, &mons[c->mon])) {
			XMoveWindow(dpy, w, c->x, c->y);
			XRaiseWindow(dpy, w);
		}
	} else if (c->isfloating) {
		floatcenter(c, c->w, c->h);
		XRaiseWindow(dpy, w);
	}
	if (!visible(c, &mons[c->mon])) hideclient(c);
	else c->hidden = 0;
	updateclientlist();
	if (!scanning) {
		arrange(&mons[c->mon]);
		if (c->mon == selmon) focus(c);
		else if (!visible(c, &mons[c->mon])) hideclient(c);
	}
}
static void unmanage(Client *c, int destroyed) {
	Monitor *m = cmon(c);
	if (!destroyed) {
		c->ignore_unmap++;
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		icccm_set_wm_state(dpy, c->win, &atoms, WithdrawnState);
		XSetWindowBorderWidth(dpy, c->win, 0);
		XSelectInput(dpy, c->win, NoEventMask);
	}
	detach(c);
	if (m->sel == c) m->sel = NULL;
	for (int i = 0; i < nmons; i++) for (int t = 0; t < 9; t++) if (mons[i].tagssel[t] == c) mons[i].tagssel[t] = NULL;
	free(c);
	updateclientlist();
	arrange(m); focus(NULL);
}
static void onmaprequest(XEvent *e) {
	XWindowAttributes wa; XMapRequestEvent *ev = &e->xmaprequest;
	if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect) return;
	if (!wintoclient(ev->window)) manage(ev->window, &wa);
}
static void onconfigurerequest(XEvent *e) {
	XConfigureRequestEvent *ev = &e->xconfigurerequest;
	Client *c = wintoclient(ev->window);
	if (c) {
		if (c->isfullscreen) {
			resizeclient(c, c->x, c->y, c->w, c->h);
		} else if (c->isfloating) {
			int nx = c->x, ny = c->y, nw = c->w, nh = c->h;
			if (ev->value_mask & CWX) nx = ev->x;
			if (ev->value_mask & CWY) ny = ev->y;
			if (ev->value_mask & CWWidth) nw = ev->width;
			if (ev->value_mask & CWHeight) nh = ev->height;
			resizeclient(c, nx, ny, nw, nh);
		} else sendconfigure(c);
	} else {
		XWindowChanges wc;
		wc.x = ev->x; wc.y = ev->y; wc.width = ev->width; wc.height = ev->height;
		wc.border_width = ev->border_width; wc.sibling = ev->above;
		wc.stack_mode = ev->detail;
		XConfigureWindow(dpy, ev->window, (unsigned int)ev->value_mask, &wc);
	}
}
static void onconfigurenotify(XEvent *e) {
	XConfigureEvent *ev = &e->xconfigure;
	if (ev->window != root) return;
	if (ev->width == sw && ev->height == sh) return;
	sw = ev->width; sh = ev->height;
	updategeom();
	for (int i = 0; i < nmons; i++)
		for (Client *c = mons[i].clients; c; c = c->next)
			if (c->isfloating && !c->isfullscreen && visible(c, &mons[i]))
				resizeclient(c, c->x, c->y, c->w, c->h);
	arrangemons(); showhideall();
}
static void onpropertynotify(XEvent *e) {
	XPropertyEvent *ev = &e->xproperty;
	Client *c = wintoclient(ev->window);
	if (!c) {
		if (ev->window == root && ev->atom == XA_WM_NAME) { statusdirty = 1; drawbars(); }
		else if (ev->atom == atoms.net[NetWMStrut] || ev->atom == atoms.net[NetWMStrutPartial] ||
		         ev->atom == atoms.net[NetWMWindowType]) { applystruts(); arrangemons(); showhideall(); }
		return;
	}
	if (ev->atom == XA_WM_NAME || ev->atom == atoms.net[NetWMName]) { updatetitle(c); drawbars(); }
	if (ev->atom == atoms.net[NetWMState]) {
		int fs = atoms_has(dpy, c->win, atoms.net[NetWMState], atoms.net[NetWMStateFullscreen]);
		if (fs != c->isfullscreen) { setfullscreen(c, fs); arrange(cmon(c)); }
	}
	if (ev->atom == atoms.net[NetWMWindowType] && !c->isfloating &&
	    atoms_has(dpy, c->win, atoms.net[NetWMWindowType], atoms.net[NetWMWindowTypeDialog])) {
		Monitor *m = cmon(c);
		c->isfloating = 1;
		floatcenter(c, c->w, c->h);
		arrange(m);
		drawbars();
	}
}
static void onunmapnotify(XEvent *e) {
	XUnmapEvent *ev = &e->xunmap;
	Client *c;
	if (ev->event != root)
		return;
	c = wintoclient(ev->window);
	if (!c) { applystruts(); arrangemons(); return; }
	if (c->ignore_unmap > 0) { c->ignore_unmap--; return; }
	unmanage(c, 0);
}
static void ondestroynotify(XEvent *e) {
	XDestroyWindowEvent *ev = &e->xdestroywindow;
	Client *c;
	if (ev->event != root)
		return;
	c = wintoclient(ev->window);
	if (c) unmanage(c, 1);
	else { applystruts(); arrangemons(); }
}
static void onclientmessage(XEvent *e) {
	XClientMessageEvent *cme = &e->xclient;
	Client *c = wintoclient(cme->window);
	EwmhStateAction action;
	if (cme->message_type == atoms.net[NetCloseWindow]) {
		killwin(wintoclient((Window)cme->data.l[0]));
		return;
	}
	if (!c) return;
	if (cme->message_type == atoms.net[NetActiveWindow]) {
		int vis = visible(c, cmon(c));
		if (!vis || selmon != c->mon) {
			if (mons[selmon].sel) setborder(mons[selmon].sel, 0);
			selmon = c->mon;
			if (!vis) {
				mons[selmon].tag = c->tag;
				arrange(&mons[selmon]);
				showhideall();
			}
		}
		focus(c);
		return;
	}
	{
		Atom fs = atoms.net[NetWMStateFullscreen];
		if (cme->message_type != atoms.net[NetWMState] ||
		    ((Atom)cme->data.l[1] != fs && (Atom)cme->data.l[2] != fs) ||
		    cme->data.l[0] < 0 || cme->data.l[0] > 2) return;
		action = (EwmhStateAction)cme->data.l[0];
	}
	if (action == EwmhStateSet) setfullscreen(c, 1);
	else if (action == EwmhStateClear) setfullscreen(c, 0);
	else setfullscreen(c, !c->isfullscreen);
	arrange(cmon(c));
	if (c->isfloating || c->isfullscreen) XRaiseWindow(dpy, c->win);
}
static void onexpose(XEvent *e) {
	for (int i = 0; i < nmons; i++) {
		Monitor *m = &mons[i];
		if (e->xexpose.window != m->barwin) continue;
		if (e->xexpose.count == 0) drawbar(m, extstatus);
		return;
	}
}
static void onfocusin(XEvent *e) {
	if (mons[selmon].sel && e->xfocus.window != mons[selmon].sel->win)
		focus(mons[selmon].sel);
}
static void onkeypress(XEvent *e) {
	KeySym ks = XLookupKeysym(&e->xkey, 0);
	unsigned int state = CLEANMASK(e->xkey.state);
	for (size_t i = 0; i < LENGTH(keys); i++)
		if (ks == keys[i].keysym && state == CLEANMASK(keys[i].mod)) {
			if (keys[i].func) keys[i].func(&keys[i].arg);
			return;
		}
}
static void onbuttonpress(XEvent *e) {
	XButtonEvent *ev = &e->xbutton;
	for (int i = 0; i < nmons; i++) {
		if (ev->window != mons[i].barwin) continue;
		if (CLEANMASK(ev->state) != 0 || ev->button != Button1) return;
		int switched = selmon != i;
		if (switched && mons[selmon].sel) setborder(mons[selmon].sel, 0);
		selmon = i;
		if (switched) focus(NULL);
		if (mons[i].modew && ev->x >= mons[i].modex && ev->x < mons[i].modex + mons[i].modew) {
			togglefloating(NULL);
		} else {
			for (int t = 0; t < 9; t++) {
				if (mons[i].tagw[t] && ev->x >= mons[i].tagx[t] && ev->x < mons[i].tagx[t] + mons[i].tagw[t]) {
					Arg a = { .i = t };
					view(&a);
					break;
				}
			}
		}
		return;
	}
	Client *c = wintoclient(ev->window);
	if (!c) return;
	if (c->mon != selmon && mons[selmon].sel) setborder(mons[selmon].sel, 0);
	selmon = c->mon;
	focus(c);
	if (CLEANMASK(ev->state) != MOD || (ev->button != Button1 && ev->button != Button3) || c->isfullscreen) {
		XAllowEvents(dpy, ReplayPointer, CurrentTime);
		return;
	}
	Monitor *m = cmon(c);
	if (!c->isfloating) { c->isfloating = 1; arrange(m); drawbars(); }
	XRaiseWindow(dpy, c->win);
	Window cw = c->win;
	int ox = c->x, oy = c->y, ow = c->w, oh = c->h;
	int sx = ev->x_root, sy = ev->y_root, button = ev->button;
	if (XGrabPointer(dpy, root, False, ButtonPressMask|ButtonReleaseMask|PointerMotionMask,
	                 GrabModeAsync, GrabModeAsync, None, None, CurrentTime) != GrabSuccess)
		return;
	XEvent e2; int done = 0;
	while (!done && !XNextEvent(dpy, &e2)) {
		if (!wintoclient(cw)) break;
		if (e2.type == MotionNotify) {
			while (XCheckTypedEvent(dpy, MotionNotify, &e2)) {}
			if (button == Button1) {
				int nx = ox + (e2.xmotion.x_root - sx);
				int ny = oy + (e2.xmotion.y_root - sy);
				resizeclient(c, nx, ny, c->w, c->h);
			} else {
				int nw = MAX(60, ow + (e2.xmotion.x_root - sx));
				int nh = MAX(40, oh + (e2.xmotion.y_root - sy));
				resizeclient(c, c->x, c->y, nw, nh);
			}
		} else if (e2.type == ButtonRelease) done = 1;
		else handle(&e2);
	}
	XUngrabPointer(dpy, CurrentTime);
	if (!wintoclient(cw)) return;
	int nm = wintomon();
	if (nm != c->mon) {
		int om = c->mon;
		detach(c);
		if (mons[om].sel == c) mons[om].sel = NULL;
		c->mon = nm; c->tag = mons[nm].tag;
		attach(c); selmon = nm;
		saveclientstate(c);
		arrangemons();
	}
	focus(c);
}
static void onmapping(XEvent *e) { XRefreshKeyboardMapping(&e->xmapping); grabkeys(); }
static void handle(XEvent *e) {
	static void (*const handlers[])(XEvent *) = {
		[MapRequest] = onmaprequest, [ConfigureRequest] = onconfigurerequest,
		[ConfigureNotify] = onconfigurenotify, [PropertyNotify] = onpropertynotify,
		[UnmapNotify] = onunmapnotify, [DestroyNotify] = ondestroynotify,
		[ClientMessage] = onclientmessage, [KeyPress] = onkeypress,
		[ButtonPress] = onbuttonpress, [FocusIn] = onfocusin,
		[Expose] = onexpose, [MappingNotify] = onmapping,
	};
	if (e->type >= 0 && e->type < (int)LENGTH(handlers) && handlers[e->type]) handlers[e->type](e);
}
static Client *dirclient(Monitor *m, Client *cur, int dir, int includefloat) {
	int cx = cur->x + cur->w / 2, cy = cur->y + cur->h / 2;
	int horiz = dir < 2, pos = dir & 1;
	Client *best = NULL, *rel = NULL, *wrap = NULL, *fb = NULL;
	long bestd = 0x7fffffffL, reld = 0x7fffffffL, wrapd = -1, fbd = 0x7fffffffL;
	for (Client *c = m->clients; c; c = c->next) {
		int dx, dy, prim, perp, gap;
		long dist;
		if (c == cur || !visible(c, m)) continue;
		if (!includefloat && c->isfloating) continue;
		dx = (c->x + c->w / 2) - cx; dy = (c->y + c->h / 2) - cy;
		prim = horiz ? dx : dy; perp = horiz ? dy : dx;
		if (pos ? prim > 0 : prim < 0) {
			gap = horiz ? (pos ? c->x - (cur->x + cur->w) : cur->x - (c->x + c->w))
			            : (pos ? c->y - (cur->y + cur->h) : cur->y - (c->y + c->h));
			if (gap < 0) gap = 0;
			dist = (long)gap * 4L + (long)ABS(perp) * 2L + ABS(prim);
			if (ABS(prim) * 2 >= ABS(perp) && dist < bestd) { bestd = dist; best = c; }
			if (dist < reld) { reld = dist; rel = c; }
			continue;
		}
		if (prim == 0) {
			dist = (long)ABS(perp);
			if (dist > 0 && c->x < cur->x + cur->w && cur->x < c->x + c->w &&
				c->y < cur->y + cur->h && cur->y < c->y + c->h &&
				dist < fbd) { fbd = dist; fb = c; }
			continue;
		}
		dist = (long)ABS(prim) * 2L - ABS(perp);
		if (dist > wrapd) { wrapd = dist; wrap = c; }
	}
	if (best) return best;
	if (rel) return rel;
	if (wrap) return wrap;
	return fb;
}
static void focusdir(const Arg *a) {
	Monitor *m = &mons[selmon];
	Client *c = m->sel, *n;
	if (!c || !visible(c, m)) { focus(NULL); return; }
	n = dirclient(m, c, a->i, 1);
	if (!n) {
		Arg b = { .i = (a->i == 1 || a->i == 3) ? 1 : -1 };
		focusnext(&b);
		return;
	}
	focus(n);
}
static void focusnext(const Arg *a) {
	Monitor *m = &mons[selmon];
	Client *c = m->sel, *n = NULL, *p;
	if (!c || !visible(c, m)) { focus(NULL); return; }
	if (a->i >= 0) {
		for (n = c->next; n; n = n->next) if (visible(n, m)) break;
		if (!n) for (n = m->clients; n && n != c; n = n->next) if (visible(n, m)) break;
	} else {
		for (p = m->clients; p && p != c; p = p->next) if (visible(p, m)) n = p;
		if (!n) for (p = m->clients; p; p = p->next) if (p != c && visible(p, m)) n = p;
	}
	if (n) focus(n);
}
static void movewindir(const Arg *a) {
	Monitor *m = &mons[selmon];
	Client *c = m->sel;
	if (!c || c->isfullscreen) return;
	if (c->isfloating) {
		int nx = c->x, ny = c->y;
		if (a->i == 0) nx -= 32;
		if (a->i == 1) nx += 32;
		if (a->i == 2) ny -= 32;
		if (a->i == 3) ny += 32;
		resizeclient(c, nx, ny, c->w, c->h);
		return;
	}
	Client *n = dirclient(m, c, a->i, 0);
	if (!n) {
		Client *p = NULL, *nx = NULL, *q;
		for (q = m->clients; q; q = q->next) { if (!visible(q,m) || q->isfloating || q->isfullscreen) continue; if (q == c) break; p = q; }
		if (q == c) for (nx = c->next; nx; nx = nx->next) if (visible(nx,m) && !nx->isfloating && !nx->isfullscreen) break;
		n = (a->i == 1 || a->i == 3) ? nx : p;
	}
	if (!n) return;
	Client **pc = &m->clients, **pn = &m->clients;
	while (*pc && *pc != c) pc = &(*pc)->next;
	while (*pn && *pn != n) pn = &(*pn)->next;
	if (*pc && *pn && *pc != *pn) {
		if (c->next == n) { *pc = n; c->next = n->next; n->next = c; }
		else if (n->next == c) { *pn = c; n->next = c->next; c->next = n; }
		else {
			Client *tmp = c->next; c->next = n->next; n->next = tmp;
			tmp = *pc; *pc = *pn; *pn = tmp;
		}
	}
	saveclientstate(c);
	saveclientstate(n);
	updateclientlist();
	arrange(m); focus(c);
}
static void resizewin(const Arg *a) {
	Monitor *m = &mons[selmon];
	Client *c = m->sel;
	if (!c || c->isfullscreen) return;
	if (c->isfloating) {
		int nw = c->w, nh = c->h;
		if (a->i == 0) nw -= 32;
		if (a->i == 1) nw += 32;
		if (a->i == 2) nh -= 32;
		if (a->i == 3) nh += 32;
		resizeclient(c, c->x, c->y, MAX(nw, 80), MAX(nh, 50));
		return;
	}
	{
		Client *pv = NULL, *nx = NULL, *q;
		int ismaster = 0, passed = 0, seenmaster = 0;
		for (q = m->clients; q; q = q->next) {
			if (!visible(q, m) || q->isfloating || q->isfullscreen) continue;
			if (!seenmaster) {
				seenmaster = 1;
				if (q == c) { ismaster = 1; passed = 1; }
				continue;
			}
			if (q == c) { passed = 1; continue; }
			if (!passed) pv = q;
			else if (!nx) nx = q;
		}
		if (a->i == 2 || a->i == 3) {
			Client *o = NULL;
			int cd = 0, od = 0;
			if (ismaster) return;
			if (a->i == 2) {
				if (pv) { o = pv; cd = 10; od = -10; }
				else if (nx) { o = nx; cd = -10; od = 10; }
			} else {
				if (nx) { o = nx; cd = 10; od = -10; }
				else if (pv) { o = pv; cd = -10; od = 10; }
			}
			if (!o) return;
			c->vw = CLAMP(c->vw + cd, 40, 250);
			o->vw = CLAMP(o->vw + od, 40, 250);
			saveclientstate(c);
			saveclientstate(o);
		} else {
			m->mfact = CLAMP(m->mfact + (a->i == 1 ? 0.02f : -0.02f), 0.1f, 0.9f);
			savetags();
		}
	}
	arrange(m);
}
static void togglefloating(const Arg *a) {
	(void)a;
	Client *c = mons[selmon].sel;
	Monitor *m = &mons[selmon];
	if (!c) return;
	if (c->isfullscreen) setfullscreen(c, 0);
	c->isfloating = !c->isfloating;
	if (c->isfloating) {
		floatcenter(c, MAX(m->ww * 2 / 3, 200), MAX(m->wh * 2 / 3, 150));
		XRaiseWindow(dpy, c->win);
	}
	arrange(m);
	drawbars();
}
static void spawncmd(const Arg *a) {
	if (!a || !a->v) return;
	if (fork() == 0) {
		if (dpy) close(ConnectionNumber(dpy));
		setsid();
		signal(SIGCHLD, SIG_DFL);
		execvp(a->v[0], (char *const *)a->v);
		perror(a->v[0]);
		_exit(127);
	}
}
static void killwin(Client *c) {
	if (!c) return;
	if (has_protocol(dpy, c->win, &atoms, atoms.wm[WmDeleteWindow])) {
		send_protocol(dpy, c->win, &atoms, atoms.wm[WmDeleteWindow]);
		c->close_deadline = now_ms() + CLOSE_TIMEOUT_MS;
	} else XKillClient(dpy, c->win);
}
static void killclient(const Arg *a) {
	(void)a;
	killwin(mons[selmon].sel);
}
static void quitwm(const Arg *a) { (void)a; running = 0; }
static void reloadwm(const Arg *a) { (void)a; reloading = 1; running = 0; }
static void togglefullscreen(const Arg *a) {
	(void)a;
	Client *c = mons[selmon].sel;
	if (!c) return;
	setfullscreen(c, !c->isfullscreen);
	arrange(cmon(c));
}
static void togglebar(const Arg *a) {
	(void)a;
	showbar = !showbar;
	applystruts();
	arrangemons();
	showhideall();
	drawbars();
}
static void togglelayout(const Arg *a) {
	(void)a;
	Monitor *m = &mons[selmon];
	m->layout = !m->layout;
	arrange(m);
	focus(NULL);
	drawbars();
}
static void focusmon(const Arg *a) {
	if (nmons <= 1) return;
	Monitor *old = &mons[selmon];
	if (old->sel) setborder(old->sel, 0);
	selmon = (selmon + a->i + nmons) % nmons;
	focus(NULL);
}
static void tagmon(const Arg *a) {
	Client *c = mons[selmon].sel;
	int old, ni;
	if (!c || nmons <= 1) return;
	old = selmon; ni = (selmon + a->i + nmons) % nmons;
	if (mons[old].sel) setborder(mons[old].sel, 0);
	detach(c);
	c->mon = ni; c->tag = mons[ni].tag;
	attach(c); selmon = ni;
	saveclientstate(c);
	if (mons[old].sel == c) mons[old].sel = NULL;
	arrange(&mons[old]); arrange(&mons[ni]);
	showhideall(); focus(c);
}
static void view(const Arg *a) {
	if ((unsigned int)a->i > 8) return;
	if (a->i == mons[selmon].tag) { focus(NULL); return; }
	mons[selmon].tag = a->i;
	arrange(&mons[selmon]); showhideall(); focus(NULL);
}
static void tag(const Arg *a) {
	Client *c = mons[selmon].sel;
	if (!c || (unsigned int)a->i > 8 || c->tag == a->i) return;
	c->tag = a->i;
	saveclientstate(c);
	arrange(&mons[selmon]); showhideall(); focus(NULL);
}
static int xerror(Display *d, XErrorEvent *ee) {
	(void)d; (void)ee; return 0;
}
static int xerrorstart(Display *d, XErrorEvent *ee) {
	(void)d; (void)ee;
	die("another window manager is already running");
	return 0;
}
static void scan(void) {
	unsigned int num; Window d1, d2, *wins = NULL;
	XWindowAttributes wa;
	if (!XQueryTree(dpy, root, &d1, &d2, &wins, &num)) return;
	scanning = 1;
	for (unsigned int i = 0; i < num; i++) {
		if (!XGetWindowAttributes(dpy, wins[i], &wa)) continue;
		if (wa.override_redirect) continue;
		if (wa.map_state != IsViewable) {
			long d[10];
			if (!readclientstate(wins[i], d)) continue;
		}
		if (!wintoclient(wins[i])) manage(wins[i], &wa);
	}
	scanning = 0;
	if (wins) XFree(wins);
	for (int i = 0; i < nmons; i++) {
		Client *c = mons[i].clients;
		mons[i].clients = NULL;
		while (c) {
			Client *nx = c->next, **pp = &mons[i].clients;
			while (*pp && (*pp)->ord <= c->ord) pp = &(*pp)->next;
			c->next = *pp; *pp = c; c = nx;
		}
	}
	arrangemons();
	{
		unsigned char *p = NULL;
		unsigned long n = 0;
		int format = 0;
		Client *ac = NULL;
		if (atoms_get(dpy, root, atoms.net[NetActiveWindow], XA_WINDOW, &p, &n, &format) && p && n && format == 32)
			ac = wintoclient((Window)((long *)p)[0]);
		if (p) XFree(p);
		if (ac) selmon = ac->mon;
		focus(ac);
	}
}
static const struct { const char *atom, *env; } rootbgprops[] = {
	{ "_XROOTPM_ID", "LSWM_ROOT_PMID" },
	{ "ESETROOT_PMAP_ID", "LSWM_ROOT_ESID" },
};
static int rootbgid(Atom a, long *out) {
	unsigned char *p = NULL;
	unsigned long n = 0;
	int f = 0, ok = 0;
	if (atoms_get(dpy, root, a, AnyPropertyType, &p, &n, &f) && p && n && f == 32) { *out = ((long *)p)[0]; ok = 1; }
	if (p) XFree(p);
	return ok;
}
static void saverootbg(void) {
	long v;
	char buf[32];
	for (size_t i = 0; i < LENGTH(rootbgprops); i++)
		if (rootbgid(XInternAtom(dpy, rootbgprops[i].atom, False), &v)) {
			snprintf(buf, sizeof(buf), "%ld", v);
			setenv(rootbgprops[i].env, buf, 1);
		}
}
static void restorerootbg(void) {
	long vals[2] = { 0, 0 }, bg = 0, v;
	Atom a[2];
	for (size_t i = 0; i < LENGTH(rootbgprops); i++) {
		const char *e = getenv(rootbgprops[i].env);
		a[i] = XInternAtom(dpy, rootbgprops[i].atom, False);
		if (e) vals[i] = strtol(e, NULL, 10);
		if (!bg) bg = vals[i];
		unsetenv(rootbgprops[i].env);
	}
	if (!bg) return;
	{
		int x, y;
		unsigned int w, h, bw, depth;
		Window r;
		if (XGetGeometry(dpy, (Window)bg, &r, &x, &y, &w, &h, &bw, &depth)) {
			XSetWindowBackgroundPixmap(dpy, root, (Pixmap)bg);
			XClearWindow(dpy, root);
		}
	}
	for (size_t i = 0; i < LENGTH(rootbgprops); i++)
		if (vals[i] && !rootbgid(a[i], &v))
			XChangeProperty(dpy, root, a[i], XA_PIXMAP, 32, PropModeReplace, (unsigned char *)&vals[i], 1);
}
static void setup(void) {
	screen = DefaultScreen(dpy);
	root = RootWindow(dpy, screen);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	atoms_init(&atoms, dpy);
	restorerootbg();
	showbar = bar;
	usebar = bar;
	ipc_path = getenv("LSWM_SOCKET");
	if (!ipc_path || !*ipc_path) ipc_path = IPC_SOCKET_PATH;
	if (ipc_init(&ipc, ipc_path) < 0)
		die("cannot create IPC socket (is another lswm running?)");
	borders_init(&borders, dpy, screen, borderpx, col_sel, col_norm);
	defcurs = XCreateFontCursor(dpy, XC_left_ptr);
	XDefineCursor(dpy, root, defcurs);
	if (usebar) {
		xfont = font[0] ? XftFontOpenName(dpy, screen, font) : NULL;
		if (!xfont) xfont = XftFontOpenName(dpy, screen, "monospace");
		if (!xfont) xfont = XftFontOpenName(dpy, screen, "fixed");
	}
	if (xfont) {
		bar_h = xfont->ascent + xfont->descent + 2 * (int)barpad;
		{
			const char *specs[] = { col_bg, col_fg, col_sel, col_selfg, col_status, col_occ };
			for (size_t i = 0; i < LENGTH(barcols); i++) allocxft(barcols[i], specs[i]);
		}
	}
	updategeom();
	XSetWindowAttributes wa = {0};
	wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask|
	                StructureNotifyMask|PropertyChangeMask;
	XChangeWindowAttributes(dpy, root, CWEventMask, &wa);
	wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	atoms_set_window(dpy, wmcheckwin, atoms.net[NetSupportingWMCheck], wmcheckwin);
	XChangeProperty(dpy, wmcheckwin, atoms.net[NetWMName], atoms.utf8, 8, PropModeReplace, (const unsigned char *)"lswm", 4);
	atoms_set_window(dpy, root, atoms.net[NetSupportingWMCheck], wmcheckwin);
	ewmh_set_supported(dpy, root, &atoms);
	atoms_set_cardinal(dpy, root, atoms.net[NetNumberOfDesktops], WORKSPACES);
	grabkeys();
	XFlush(dpy);
}
static void cleanup(void) {
	savetags();
	if (reloading) saverootbg();
	for (int i = 0; i < nmons; i++) {
		if (mons[i].pix) XFreePixmap(dpy, mons[i].pix);
		if (mons[i].gc) XFreeGC(dpy, mons[i].gc);
		if (mons[i].barwin) XDestroyWindow(dpy, mons[i].barwin);
		Client *c = mons[i].clients;
		while (c) { Client *nx = c->next; free(c); c = nx; }
	}
	free(mons); mons = NULL; nmons = 0;
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	if (defcurs) XFreeCursor(dpy, defcurs);
	if (xfont) {
		Visual *vis = DefaultVisual(dpy, screen);
		Colormap cmap = DefaultColormap(dpy, screen);
		for (size_t i = 0; i < LENGTH(barcols); i++) XftColorFree(dpy, vis, cmap, barcols[i]);
		XftFontClose(dpy, xfont);
		xfont = NULL;
	}
	if (wmcheckwin) {
		XDeleteProperty(dpy, root, atoms.net[NetSupportingWMCheck]);
		XDestroyWindow(dpy, wmcheckwin);
		wmcheckwin = None;
	}
	ipc_cleanup(&ipc, ipc_path);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	if (!reloading) ewmh_set_active_window(dpy, root, &atoms, None);
	XSelectInput(dpy, root, NoEventMask);
	borders_free(&borders, dpy);
	XSync(dpy, False);
	XCloseDisplay(dpy);
	dpy = NULL;
}
static int closetimeouts(void) {
	long now = now_ms(), best = -1;
	for (int i = 0; i < nmons; i++)
		for (Client *c = mons[i].clients; c; c = c->next) {
			long left;
			if (c->close_deadline <= 0) continue;
			if (now >= c->close_deadline) {
				XKillClient(dpy, c->win);
				c->close_deadline = 0;
				continue;
			}
			left = c->close_deadline - now;
			if (best < 0 || left < best) best = left;
		}
	if (best < 0) return -1;
	return best > 60000 ? 60000 : (int)best;
}
static void run(void) {
	XEvent ev;
	while (running) {
		struct pollfd fds[2 + IPC_MAX_CLIENTS];
		int poll_index[IPC_MAX_CLIENTS];
		int nfds = 0, listen_index = -1, n, timeout;
		while (XPending(dpy)) {
			XNextEvent(dpy, &ev);
			handle(&ev);
		}
		XFlush(dpy);
		if (!running) break;
		fds[nfds].fd = ConnectionNumber(dpy);
		fds[nfds].events = POLLIN;
		nfds++;
		if (ipc.listen_fd >= 0) {
			listen_index = nfds;
			fds[nfds].fd = ipc.listen_fd;
			fds[nfds].events = POLLIN;
			nfds++;
		}
		for (int i = 0; i < IPC_MAX_CLIENTS; i++) {
			IpcClient *client = &ipc.clients[i];
			poll_index[i] = -1;
			if (client->fd < 0) continue;
			poll_index[i] = nfds;
			fds[nfds].fd = client->fd;
			fds[nfds].events = POLLIN;
			if (ipc_has_output(client)) fds[nfds].events |= POLLOUT;
			nfds++;
		}
		timeout = closetimeouts();
		n = poll(fds, (nfds_t)nfds, timeout);
		if (n < 0) {
			if (errno == EINTR) continue;
			die("poll failed");
		}
		if (n == 0) continue;
		if (fds[0].revents & (POLLHUP | POLLERR)) { running = 0; break; }
		if (fds[0].revents & POLLIN) {
			while (XPending(dpy)) {
				XNextEvent(dpy, &ev);
				handle(&ev);
			}
		}
		if (listen_index >= 0 && (fds[listen_index].revents & POLLIN))
			ipc_accept(&ipc);
		for (int i = 0; i < IPC_MAX_CLIENTS; i++) {
			IpcClient *client = &ipc.clients[i];
			short revents;
			if (client->fd < 0 || poll_index[i] < 0) continue;
			revents = fds[poll_index[i]].revents;
			if (revents & (POLLIN | POLLHUP | POLLERR))
				ipc_read_client(client, ipccmd);
			if (client->fd >= 0 && (revents & POLLOUT))
				ipc_flush_client(client);
			if (client->fd >= 0 && client->closing && !ipc_has_output(client))
				ipc_close_client(client);
		}
	}
}
static int pnum(const char *s, long *out, long lo, long hi) {
	char *e;
	errno = 0;
	long v = strtol(s, &e, 10);
	if (errno || e == s || *e || v < lo || v > hi) return -1;
	*out = v;
	return 0;
}
static void ipccmd(char *line, char *reply, size_t sz) {
	char *t[4];
	int n = 0;
	long v;
	for (char *p = strtok(line, " \t\r\n"); p && n < 4; p = strtok(NULL, " \t\r\n")) t[n++] = p;
	if (n == 0) { snprintf(reply, sz, "error: empty command\n"); return; }
	if (!strcmp(t[0], "focus")) {
		if (n == 2 && !strcmp(t[1], "next")) { Arg a = { .i = 1 }; focusnext(&a); snprintf(reply, sz, "ok: focus next\n"); }
		else if (n == 2 && !strcmp(t[1], "prev")) { Arg a = { .i = -1 }; focusnext(&a); snprintf(reply, sz, "ok: focus prev\n"); }
		else snprintf(reply, sz, "error: usage: focus next|prev\n");
	} else if (!strcmp(t[0], "close") && n == 1) {
		killclient(NULL); snprintf(reply, sz, "ok: close\n");
	} else if (!strcmp(t[0], "fullscreen") && n == 1) {
		togglefullscreen(NULL); snprintf(reply, sz, "ok: fullscreen\n");
	} else if (!strcmp(t[0], "workspace") && n == 2) {
		if (pnum(t[1], &v, 1, 9) < 0) snprintf(reply, sz, "error: workspace must be 1..9\n");
		else { Arg a = { .i = (int)v - 1 }; view(&a); snprintf(reply, sz, "ok: workspace %ld\n", v); }
	} else if (!strcmp(t[0], "border_width") && n == 2) {
		if (pnum(t[1], &v, 0, 64) < 0) snprintf(reply, sz, "error: border_width must be 0..64\n");
		else {
			borders.width = (unsigned int)v;
			for (int i = 0; i < nmons; i++)
				for (Client *c = mons[i].clients; c; c = c->next) setborder(c, isfocused(c));
			arrangemons(); showhideall();
			snprintf(reply, sz, "ok: border_width %ld\n", v);
		}
	} else if (!strcmp(t[0], "border_color") && n == 3) {
		if (borders_set(&borders, dpy, t[1], t[2]) < 0) snprintf(reply, sz, "error: invalid colour (use #RRGGBB or a named colour)\n");
		else {
			for (int i = 0; i < nmons; i++)
				for (Client *c = mons[i].clients; c; c = c->next) setborder(c, isfocused(c));
			snprintf(reply, sz, "ok: border_color %s %s\n", t[1], t[2]);
		}
	} else if (!strcmp(t[0], "quit") && n == 1) {
		snprintf(reply, sz, "ok: quit\n"); running = 0;
	} else if (!strcmp(t[0], "restart") && n == 1) {
		snprintf(reply, sz, "ok: restart\n"); reloading = 1; running = 0;
	} else {
		snprintf(reply, sz, "error: unknown command (focus next|prev, close, fullscreen, workspace <1-9>, border_width <px>, border_color <hex> <hex>, quit, restart)\n");
	}
}
static void on_signal(int sig) {
	(void)sig;
	running = 0;
}
int main(int argc, char **argv) {
	struct sigaction sa;
	(void)argc;
	signal(SIGCHLD, SIG_IGN);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	dpy = XOpenDisplay(NULL);
	if (!dpy) die("cannot open display");
	XSetErrorHandler(xerrorstart);
	XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
	XSync(dpy, False);
	XSetErrorHandler(xerror);
	setup();
	scan();
	run();
	cleanup();
	if (reloading) {
		char self[4096];
		const char *src[3];
		struct { const char *p; time_t sec; long nsec; } cs[3], tmp;
		int nc = 0;
		ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
		self[0] = '\0';
		if (n > 0) {
			const char *suf = " (deleted)";
			size_t len;
			self[n] = '\0';
			len = strlen(self);
			if (len > strlen(suf) && !strcmp(self + len - strlen(suf), suf))
				self[len - strlen(suf)] = '\0';
		}
		src[0] = self[0] ? self : NULL;
		src[1] = argv[0] && strchr(argv[0], '/') ? argv[0] : NULL;
		src[2] = "./lswm";
		for (int k = 0; k < 3; k++) {
			struct stat st;
			if (!src[k] || stat(src[k], &st) || !S_ISREG(st.st_mode) || access(src[k], X_OK)) continue;
			cs[nc].p = src[k];
			cs[nc].sec = st.st_mtim.tv_sec;
			cs[nc].nsec = st.st_mtim.tv_nsec;
			nc++;
		}
		for (int i = 0; i < nc; i++)
			for (int j = i + 1; j < nc; j++)
				if (cs[j].sec > cs[i].sec || (cs[j].sec == cs[i].sec && cs[j].nsec > cs[i].nsec)) {
					tmp = cs[i]; cs[i] = cs[j]; cs[j] = tmp;
				}
		for (int i = 0; i < nc; i++) execv(cs[i].p, argv);
		execvp(argv[0], argv);
		die("cannot re-exec for reload");
	}
	return 0;
}
