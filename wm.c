#define _POSIX_C_SOURCE 200809L
#include "lswm.h"

#include <X11/Xatom.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
};

static const char *const wm_names[WmLast] = {
	[WmProtocols] = "WM_PROTOCOLS",
	[WmDeleteWindow] = "WM_DELETE_WINDOW",
	[WmState] = "WM_STATE",
	[WmTakeFocus] = "WM_TAKE_FOCUS",
};

void atoms_init(Atoms *atoms, Display *dpy) {
	for (int i = 0; i < NetLast; i++) atoms->net[i] = XInternAtom(dpy, net_names[i], False);
	for (int i = 0; i < WmLast; i++) atoms->wm[i] = XInternAtom(dpy, wm_names[i], False);
	atoms->utf8 = XInternAtom(dpy, "UTF8_STRING", False);
}

int atoms_has(Display *dpy, Window w, Atom prop, Atom value) {
	Atom type; int format; unsigned long n, after; unsigned char *data = NULL;
	if (XGetWindowProperty(dpy, w, prop, 0, 64, False, XA_ATOM, &type, &format, &n, &after, &data) != Success || !data) return 0;
	int found = 0;
	if (format == 32)
		for (unsigned long i = 0; i < n; i++)
			if ((Atom)((long *)data)[i] == value) { found = 1; break; }
	XFree(data);
	return found;
}

int atoms_get(Display *dpy, Window w, Atom prop, Atom type, unsigned char **data, unsigned long *nitems, int *format) {
	Atom actual; int actual_format; unsigned long after; unsigned char *value = NULL;
	*data = NULL; *nitems = 0; *format = 0;
	if (XGetWindowProperty(dpy, w, prop, 0, 128, False, type, &actual, &actual_format, nitems, &after, &value) != Success || !value) return 0;
	if (type != AnyPropertyType && actual != type) { XFree(value); *nitems = 0; return 0; }
	*data = value; *format = actual_format;
	return 1;
}

void atoms_set_atoms(Display *dpy, Window w, Atom prop, const Atom *values, int count) {
	if (count > 0) XChangeProperty(dpy, w, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)values, count);
}

void atoms_set_cardinal(Display *dpy, Window w, Atom prop, long value) {
	XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&value, 1);
}

void atoms_set_cardinals(Display *dpy, Window w, Atom prop, const long *values, int count) {
	if (count > 0) XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace, (const unsigned char *)values, count);
}

void atoms_set_window(Display *dpy, Window w, Atom prop, Window value) {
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

int icccm_request_close(Display *dpy, Window w, const Atoms *atoms) {
	if (has_protocol(dpy, w, atoms, atoms->wm[WmDeleteWindow])) { send_protocol(dpy, w, atoms, atoms->wm[WmDeleteWindow]); return 1; }
	XKillClient(dpy, w);
	return 0;
}

void icccm_take_focus(Display *dpy, Window w, const Atoms *atoms) {
	if (has_protocol(dpy, w, atoms, atoms->wm[WmTakeFocus])) send_protocol(dpy, w, atoms, atoms->wm[WmTakeFocus]);
}

void icccm_set_wm_state(Display *dpy, Window w, const Atoms *atoms, long state) {
	long data[2] = { state, (long)None };
	XChangeProperty(dpy, w, atoms->wm[WmState], atoms->wm[WmState], 32, PropModeReplace, (unsigned char *)data, 2);
}

Window ewmh_create_check_window(Display *dpy, Window root, const Atoms *atoms, const char *name) {
	Window check = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	atoms_set_window(dpy, check, atoms->net[NetSupportingWMCheck], check);
	XChangeProperty(dpy, check, atoms->net[NetWMName], atoms->utf8, 8, PropModeReplace, (const unsigned char *)name, (int)strlen(name));
	atoms_set_window(dpy, root, atoms->net[NetSupportingWMCheck], check);
	return check;
}

void ewmh_set_supported(Display *dpy, Window root, const Atoms *atoms) {
	static const int ids[] = {
		NetSupported, NetWMName, NetWMState, NetWMStateFullscreen, NetActiveWindow,
		NetWMWindowType, NetWMWindowTypeDialog, NetWMWindowTypeDock, NetWMWindowTypeDesktop,
		NetClientList, NetCurrentDesktop, NetNumberOfDesktops, NetWMStrut,
		NetWMStrutPartial, NetWorkarea, NetSupportingWMCheck,
	};
	Atom supported[sizeof(ids)/sizeof(ids[0])];
	for (size_t i = 0; i < sizeof(ids)/sizeof(ids[0]); i++) supported[i] = atoms->net[ids[i]];
	atoms_set_atoms(dpy, root, atoms->net[NetSupported], supported, (int)(sizeof(supported)/sizeof(supported[0])));
}

void ewmh_set_client_list(Display *dpy, Window root, const Atoms *atoms, const Window *wins, size_t count) {
	if (count == 0) { XDeleteProperty(dpy, root, atoms->net[NetClientList]); return; }
	XChangeProperty(dpy, root, atoms->net[NetClientList], XA_WINDOW, 32, PropModeReplace, (const unsigned char *)wins, (int)count);
}

void ewmh_set_active_window(Display *dpy, Window root, const Atoms *atoms, Window w) {
	if (w == None) XDeleteProperty(dpy, root, atoms->net[NetActiveWindow]);
	else atoms_set_window(dpy, root, atoms->net[NetActiveWindow], w);
}

void ewmh_set_workarea(Display *dpy, Window root, const Atoms *atoms, const EwmhRect *area, long desktops) {
	if (desktops <= 0) return;
	long *v = calloc((size_t)desktops * 4, sizeof(*v));
	if (!v) return;
	for (long i = 0; i < desktops; i++) {
		v[i*4+0] = area->x; v[i*4+1] = area->y;
		v[i*4+2] = area->width; v[i*4+3] = area->height;
	}
	atoms_set_cardinals(dpy, root, atoms->net[NetWorkarea], v, (int)(desktops * 4));
	free(v);
}

int ewmh_is_dock(Display *dpy, Window w, const Atoms *atoms) {
	return atoms_has(dpy, w, atoms->net[NetWMWindowType], atoms->net[NetWMWindowTypeDock]);
}

static void widen_span(long *start, long *end) {
	if (*end < *start || (*start == 0 && *end == 0)) { *start = 0; *end = INT_MAX; }
}

int ewmh_get_strut(Display *dpy, Window w, const Atoms *atoms, EwmhStrut *strut) {
	unsigned char *data = NULL; unsigned long n = 0; int format = 0;
	memset(strut, 0, sizeof(*strut));
	if (atoms_get(dpy, w, atoms->net[NetWMStrutPartial], XA_CARDINAL, &data, &n, &format) && format == 32 && n >= 12) {
		long *v = (long *)data;
		strut->left = v[0]; strut->right = v[1]; strut->top = v[2]; strut->bottom = v[3];
		strut->left_start_y = v[4]; strut->left_end_y = v[5];
		strut->right_start_y = v[6]; strut->right_end_y = v[7];
		strut->top_start_x = v[8]; strut->top_end_x = v[9];
		strut->bottom_start_x = v[10]; strut->bottom_end_x = v[11];
		XFree(data);
		widen_span(&strut->left_start_y, &strut->left_end_y);
		widen_span(&strut->right_start_y, &strut->right_end_y);
		widen_span(&strut->top_start_x, &strut->top_end_x);
		widen_span(&strut->bottom_start_x, &strut->bottom_end_x);
		return 1;
	}
	if (data) XFree(data);
	data = NULL;
	if (atoms_get(dpy, w, atoms->net[NetWMStrut], XA_CARDINAL, &data, &n, &format) && format == 32 && n >= 4) {
		long *v = (long *)data;
		strut->left = v[0]; strut->right = v[1]; strut->top = v[2]; strut->bottom = v[3];
		strut->left_start_y = strut->right_start_y = strut->top_start_x = strut->bottom_start_x = 0;
		strut->left_end_y = strut->right_end_y = strut->top_end_x = strut->bottom_end_x = INT_MAX;
		XFree(data);
		return 1;
	}
	if (data) XFree(data);
	return 0;
}

int ewmh_wants_fullscreen(Display *dpy, Window w, const Atoms *atoms) {
	return atoms_has(dpy, w, atoms->net[NetWMState], atoms->net[NetWMStateFullscreen]);
}

void ewmh_set_fullscreen(Display *dpy, Window w, const Atoms *atoms, int on) {
	unsigned char *data = NULL; unsigned long n = 0; int format = 0;
	Atom states[32]; int count = 0, present = 0;
	if (atoms_get(dpy, w, atoms->net[NetWMState], XA_ATOM, &data, &n, &format) && format == 32) {
		long *v = (long *)data;
		for (unsigned long i = 0; i < n && count < 31; i++) {
			if ((Atom)v[i] != atoms->net[NetWMStateFullscreen]) states[count++] = (Atom)v[i];
			else present = 1;
		}
		if (n > 31 && !present)
			for (unsigned long i = 31; i < n; i++)
				if ((Atom)v[i] == atoms->net[NetWMStateFullscreen]) present = 1;
	}
	if (data) XFree(data);
	if ((on && present) || (!on && !present)) return;
	if (on) states[count++] = atoms->net[NetWMStateFullscreen];
	if (count > 0) atoms_set_atoms(dpy, w, atoms->net[NetWMState], states, count);
	else XDeleteProperty(dpy, w, atoms->net[NetWMState]);
}

int ewmh_parse_state_message(const XClientMessageEvent *ev, const Atoms *atoms, EwmhStateAction *action) {
	if (ev->message_type != atoms->net[NetWMState]) return 0;
	Atom fs = atoms->net[NetWMStateFullscreen];
	if ((Atom)ev->data.l[1] != fs && (Atom)ev->data.l[2] != fs) return 0;
	switch (ev->data.l[0]) {
	case 0: *action = EwmhStateClear; break;
	case 1: *action = EwmhStateSet; break;
	case 2: *action = EwmhStateToggle; break;
	default: return 0;
	}
	return 1;
}

static int alloc_color(Display *dpy, Colormap cmap, const char *spec, unsigned long *pixel) {
	XColor color;
	if (!spec || !*spec) return 0;
	if (!XParseColor(dpy, cmap, spec, &color)) return 0;
	if (!XAllocColor(dpy, cmap, &color)) return 0;
	*pixel = color.pixel;
	return 1;
}

void borders_init(Borders *b, Display *dpy, int screen, unsigned int width, const char *focused, const char *unfocused) {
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

void borders_free(Borders *b, Display *dpy) {
	unsigned long pixels[2]; int count = 0;
	if (b->focused) pixels[count++] = b->focused;
	if (b->unfocused) pixels[count++] = b->unfocused;
	if (count > 0) XFreeColors(dpy, b->colormap, pixels, count, 0);
	b->focused = b->unfocused = 0;
}

int borders_set(Borders *b, Display *dpy, const char *focused, const char *unfocused) {
	unsigned long nf = 0, nu = 0;
	if (!alloc_color(dpy, b->colormap, focused, &nf)) return -1;
	if (!alloc_color(dpy, b->colormap, unfocused, &nu)) { XFreeColors(dpy, b->colormap, &nf, 1, 0); return -1; }
	borders_free(b, dpy);
	b->focused = nf; b->unfocused = nu;
	return 0;
}

void borders_color(const Borders *b, Display *dpy, Window w, int focused, int argb) {
	unsigned long pixel = focused ? b->focused : b->unfocused;
	if (argb) pixel |= 0xff000000UL;
	XSetWindowBorder(dpy, w, pixel);
}
