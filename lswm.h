#ifndef LSWM_H
#define LSWM_H

#include <X11/Xlib.h>
#include <stddef.h>

enum NetAtom {
	NetSupported, NetWMName, NetWMState, NetWMStateFullscreen,
	NetActiveWindow, NetWMWindowType, NetWMWindowTypeDialog,
	NetWMWindowTypeDock, NetWMWindowTypeDesktop, NetClientList,
	NetCurrentDesktop, NetNumberOfDesktops, NetWMStrut,
	NetWMStrutPartial, NetWorkarea, NetSupportingWMCheck,
	NetLSWMState, NetLSWMTags, NetLast
};

enum WmAtom { WmProtocols, WmDeleteWindow, WmState, WmTakeFocus, WmLast };

typedef struct {
	Atom net[NetLast];
	Atom wm[WmLast];
	Atom utf8;
} Atoms;

void atoms_init(Atoms *atoms, Display *dpy);
int atoms_has(Display *dpy, Window w, Atom prop, Atom value);
int atoms_get(Display *dpy, Window w, Atom prop, Atom type,
              unsigned char **data, unsigned long *nitems, int *format);
void atoms_set_atoms(Display *dpy, Window w, Atom prop, const Atom *values, int count);
void atoms_set_cardinal(Display *dpy, Window w, Atom prop, long value);
void atoms_set_cardinals(Display *dpy, Window w, Atom prop, const long *values, int count);
void atoms_set_window(Display *dpy, Window w, Atom prop, Window value);
int icccm_request_close(Display *dpy, Window w, const Atoms *atoms);
void icccm_take_focus(Display *dpy, Window w, const Atoms *atoms);
void icccm_set_wm_state(Display *dpy, Window w, const Atoms *atoms, long state);

typedef struct { int x, y, width, height; } EwmhRect;

typedef struct {
	long left, right, top, bottom;
	long left_start_y, left_end_y, right_start_y, right_end_y;
	long top_start_x, top_end_x, bottom_start_x, bottom_end_x;
} EwmhStrut;

typedef enum { EwmhStateClear, EwmhStateSet, EwmhStateToggle } EwmhStateAction;

Window ewmh_create_check_window(Display *dpy, Window root, const Atoms *atoms, const char *name);
void ewmh_set_supported(Display *dpy, Window root, const Atoms *atoms);
void ewmh_set_client_list(Display *dpy, Window root, const Atoms *atoms, const Window *wins, size_t count);
void ewmh_set_active_window(Display *dpy, Window root, const Atoms *atoms, Window w);
void ewmh_set_workarea(Display *dpy, Window root, const Atoms *atoms, const EwmhRect *area, long desktops);
int ewmh_is_dock(Display *dpy, Window w, const Atoms *atoms);
int ewmh_get_strut(Display *dpy, Window w, const Atoms *atoms, EwmhStrut *strut);
int ewmh_wants_fullscreen(Display *dpy, Window w, const Atoms *atoms);
void ewmh_set_fullscreen(Display *dpy, Window w, const Atoms *atoms, int on);
int ewmh_parse_state_message(const XClientMessageEvent *ev, const Atoms *atoms, EwmhStateAction *action);

typedef struct {
	unsigned int width;
	unsigned long focused, unfocused;
	Colormap colormap;
} Borders;

void borders_init(Borders *b, Display *dpy, int screen, unsigned int width, const char *focused, const char *unfocused);
void borders_free(Borders *b, Display *dpy);
int borders_set(Borders *b, Display *dpy, const char *focused, const char *unfocused);
void borders_color(const Borders *b, Display *dpy, Window w, int focused, int argb);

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

int ipc_init(Ipc *ipc, const char *path);
void ipc_cleanup(Ipc *ipc, const char *path);
void ipc_accept(Ipc *ipc);
void ipc_read_client(IpcClient *client, IpcCmdFn command);
void ipc_flush_client(IpcClient *client);
void ipc_close_client(IpcClient *client);
int ipc_has_output(const IpcClient *client);

#endif
