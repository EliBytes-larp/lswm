#define _POSIX_C_SOURCE 200809L
#include "lswm.h"

#include <X11/Xatom.h>
#include <stdlib.h>
#include <string.h>

static const char *const net_names[NetLast] = {
	[NetSupported]        = "_NET_SUPPORTED",
	[NetWMName]           = "_NET_WM_NAME",
	[NetWMState]          = "_NET_WM_STATE",
	[NetWMStateFullscreen] = "_NET_WM_STATE_FULLSCREEN",
	[NetActiveWindow]     = "_NET_ACTIVE_WINDOW",
	[NetWMWindowType]     = "_NET_WM_WINDOW_TYPE",
	[NetWMWindowTypeDialog] = "_NET_WM_WINDOW_TYPE_DIALOG",
	[NetWMWindowTypeDock] = "_NET_WM_WINDOW_TYPE_DOCK",
	[NetWMWindowTypeDesktop] = "_NET_WM_WINDOW_TYPE_DESKTOP",
	[NetClientList]       = "_NET_CLIENT_LIST",
	[NetCurrentDesktop]   = "_NET_CURRENT_DESKTOP",
	[NetNumberOfDesktops] = "_NET_NUMBER_OF_DESKTOPS",
	[NetWMStrut]          = "_NET_WM_STRUT",
	[NetWMStrutPartial]   = "_NET_WM_STRUT_PARTIAL",
	[NetWorkarea]         = "_NET_WORKAREA",
	[NetSupportingWMCheck] = "_NET_SUPPORTING_WM_CHECK",
	[NetLSWMState]        = "_LSWM_STATE",
	[NetLSWMTags]         = "_LSWM_TAGS",
};

static const char *const wm_names[WmLast] = {
	[WmProtocols]    = "WM_PROTOCOLS",
	[WmDeleteWindow] = "WM_DELETE_WINDOW",
	[WmState]        = "WM_STATE",
	[WmTakeFocus]    = "WM_TAKE_FOCUS",
};

void atoms_init(Atoms *atoms, Display *dpy)
{
	int i;

	for (i = 0; i < NetLast; i++)
		atoms->net[i] = XInternAtom(dpy, net_names[i], False);
	for (i = 0; i < WmLast; i++)
		atoms->wm[i] = XInternAtom(dpy, wm_names[i], False);
	atoms->utf8 = XInternAtom(dpy, "UTF8_STRING", False);
}

int atoms_has_property(Display *dpy, Window w, Atom prop, Atom value)
{
	Atom actual_type;
	int actual_format, found = 0;
	unsigned long nitems, bytes_after;
	unsigned char *data = NULL;

	if (XGetWindowProperty(dpy, w, prop, 0, 64, False, XA_ATOM,
	                       &actual_type, &actual_format, &nitems,
	                       &bytes_after, &data) != Success)
		return 0;
	if (!data)
		return 0;
	if (actual_format == 32) {
		long *values = (long *)data;
		for (unsigned long i = 0; i < nitems; i++) {
			if ((Atom)values[i] == value) {
				found = 1;
				break;
			}
		}
	}
	XFree(data);
	return found;
}

int atoms_get_property(Display *dpy, Window w, Atom prop, Atom type,
                       unsigned char **data, unsigned long *nitems, int *format)
{
	Atom actual_type;
	int actual_format;
	unsigned long bytes_after;
	unsigned char *value = NULL;

	*data = NULL;
	*nitems = 0;
	*format = 0;
	if (XGetWindowProperty(dpy, w, prop, 0, 128, False, type,
	                       &actual_type, &actual_format, nitems,
	                       &bytes_after, &value) != Success || !value)
		return 0;
	if (type != AnyPropertyType && actual_type != type) {
		XFree(value);
		*nitems = 0;
		return 0;
	}
	*data = value;
	*format = actual_format;
	return 1;
}

void atoms_set_atoms(Display *dpy, Window w, Atom prop, const Atom *values, int count)
{
	long *data;
	int i;

	if (count <= 0)
		return;
	data = malloc((size_t)count * sizeof(*data));
	if (!data)
		return;
	for (i = 0; i < count; i++)
		data[i] = (long)values[i];
	XChangeProperty(dpy, w, prop, XA_ATOM, 32, PropModeReplace,
	                (unsigned char *)data, count);
	free(data);
}

void atoms_set_cardinal(Display *dpy, Window w, Atom prop, long value)
{
	XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace,
	                (unsigned char *)&value, 1);
}

void atoms_set_cardinals(Display *dpy, Window w, Atom prop, const long *values, int count)
{
	if (count <= 0)
		return;
	XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace,
	                (const unsigned char *)values, count);
}

void atoms_set_window(Display *dpy, Window w, Atom prop, Window value)
{
	long data = (long)value;

	XChangeProperty(dpy, w, prop, XA_WINDOW, 32, PropModeReplace,
	                (unsigned char *)&data, 1);
}

void atoms_set_windows(Display *dpy, Window w, Atom prop, const Window *values, int count)
{
	long *data;
	int i;

	if (count <= 0)
		return;
	data = malloc((size_t)count * sizeof(*data));
	if (!data)
		return;
	for (i = 0; i < count; i++)
		data[i] = (long)values[i];
	XChangeProperty(dpy, w, prop, XA_WINDOW, 32, PropModeReplace,
	                (unsigned char *)data, count);
	free(data);
}

void atoms_set_utf8(Display *dpy, Window w, Atom prop, Atom utf8, const char *text)
{
	XChangeProperty(dpy, w, prop, utf8, 8, PropModeReplace,
	                (const unsigned char *)text, (int)strlen(text));
}

void atoms_delete(Display *dpy, Window w, Atom prop)
{
	XDeleteProperty(dpy, w, prop);
}

#include <string.h>

int icccm_supports_protocol(Display *dpy, Window w, const Atoms *atoms, Atom protocol)
{
	return atoms_has_property(dpy, w, atoms->wm[WmProtocols], protocol);
}

void icccm_send_protocol(Display *dpy, Window w, const Atoms *atoms, Atom protocol)
{
	XEvent ev;

	memset(&ev, 0, sizeof(ev));
	ev.type = ClientMessage;
	ev.xclient.window = w;
	ev.xclient.message_type = atoms->wm[WmProtocols];
	ev.xclient.format = 32;
	ev.xclient.data.l[0] = (long)protocol;
	ev.xclient.data.l[1] = (long)CurrentTime;
	XSendEvent(dpy, w, False, NoEventMask, &ev);
}

int icccm_request_close(Display *dpy, Window w, const Atoms *atoms)
{
	if (icccm_supports_protocol(dpy, w, atoms, atoms->wm[WmDeleteWindow])) {
		icccm_send_protocol(dpy, w, atoms, atoms->wm[WmDeleteWindow]);
		return 1;
	}
	XKillClient(dpy, w);
	return 0;
}

void icccm_take_focus(Display *dpy, Window w, const Atoms *atoms)
{
	if (icccm_supports_protocol(dpy, w, atoms, atoms->wm[WmTakeFocus]))
		icccm_send_protocol(dpy, w, atoms, atoms->wm[WmTakeFocus]);
}

void icccm_set_wm_state(Display *dpy, Window w, const Atoms *atoms, long state)
{
	long data[2];

	data[0] = state;
	data[1] = (long)None;
	XChangeProperty(dpy, w, atoms->wm[WmState], atoms->wm[WmState], 32,
	                PropModeReplace, (unsigned char *)data, 2);
}

#include <X11/Xatom.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

Window ewmh_create_check_window(Display *dpy, Window root, const Atoms *atoms,
                               const char *wm_name)
{
	Window check = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);

	atoms_set_window(dpy, check, atoms->net[NetSupportingWMCheck], check);
	atoms_set_utf8(dpy, check, atoms->net[NetWMName], atoms->utf8, wm_name);
	atoms_set_window(dpy, root, atoms->net[NetSupportingWMCheck], check);
	return check;
}

void ewmh_destroy_check_window(Display *dpy, Window check_window)
{
	if (check_window)
		XDestroyWindow(dpy, check_window);
}

void ewmh_set_supported(Display *dpy, Window root, const Atoms *atoms)
{
	const Atom supported[] = {
		atoms->net[NetSupported],
		atoms->net[NetWMName],
		atoms->net[NetWMState],
		atoms->net[NetWMStateFullscreen],
		atoms->net[NetActiveWindow],
		atoms->net[NetWMWindowType],
		atoms->net[NetWMWindowTypeDialog],
		atoms->net[NetWMWindowTypeDock],
		atoms->net[NetWMWindowTypeDesktop],
		atoms->net[NetClientList],
		atoms->net[NetCurrentDesktop],
		atoms->net[NetNumberOfDesktops],
		atoms->net[NetWMStrut],
		atoms->net[NetWMStrutPartial],
		atoms->net[NetWorkarea],
		atoms->net[NetSupportingWMCheck],
	};

	atoms_set_atoms(dpy, root, atoms->net[NetSupported], supported,
	                (int)(sizeof(supported) / sizeof(supported[0])));
}

void ewmh_set_client_list(Display *dpy, Window root, const Atoms *atoms,
                         const Window *wins, size_t count)
{
	if (count == 0) {
		atoms_delete(dpy, root, atoms->net[NetClientList]);
		return;
	}
	atoms_set_windows(dpy, root, atoms->net[NetClientList], wins, (int)count);
}

void ewmh_set_active_window(Display *dpy, Window root, const Atoms *atoms, Window w)
{
	if (w == None)
		atoms_delete(dpy, root, atoms->net[NetActiveWindow]);
	else
		atoms_set_window(dpy, root, atoms->net[NetActiveWindow], w);
}

void ewmh_set_current_desktop(Display *dpy, Window root, const Atoms *atoms, long desktop)
{
	atoms_set_cardinal(dpy, root, atoms->net[NetCurrentDesktop], desktop);
}

void ewmh_set_number_of_desktops(Display *dpy, Window root, const Atoms *atoms, long count)
{
	atoms_set_cardinal(dpy, root, atoms->net[NetNumberOfDesktops], count);
}

void ewmh_set_workarea(Display *dpy, Window root, const Atoms *atoms,
                      const EwmhRect *area, long desktops)
{
	long *values;
	long i;

	if (desktops <= 0)
		return;
	values = calloc((size_t)desktops * 4, sizeof(*values));
	if (!values)
		return;
	for (i = 0; i < desktops; i++) {
		values[i * 4 + 0] = area->x;
		values[i * 4 + 1] = area->y;
		values[i * 4 + 2] = area->width;
		values[i * 4 + 3] = area->height;
	}
	atoms_set_cardinals(dpy, root, atoms->net[NetWorkarea], values, (int)(desktops * 4));
	free(values);
}

int ewmh_is_dock(Display *dpy, Window w, const Atoms *atoms)
{
	return atoms_has_property(dpy, w, atoms->net[NetWMWindowType],
	                          atoms->net[NetWMWindowTypeDock]);
}

static void widen_span(long *start, long *end)
{
	if (*end < *start || (*start == 0 && *end == 0)) {
		*start = 0;
		*end = INT_MAX;
	}
}

int ewmh_get_strut(Display *dpy, Window w, const Atoms *atoms, EwmhStrut *strut)
{
	unsigned char *data = NULL;
	unsigned long nitems = 0;
	int format = 0;

	memset(strut, 0, sizeof(*strut));

	if (atoms_get_property(dpy, w, atoms->net[NetWMStrutPartial], XA_CARDINAL,
	                       &data, &nitems, &format) && format == 32 && nitems >= 12) {
		long *v = (long *)data;
		strut->left = v[0];
		strut->right = v[1];
		strut->top = v[2];
		strut->bottom = v[3];
		strut->left_start_y = v[4];
		strut->left_end_y = v[5];
		strut->right_start_y = v[6];
		strut->right_end_y = v[7];
		strut->top_start_x = v[8];
		strut->top_end_x = v[9];
		strut->bottom_start_x = v[10];
		strut->bottom_end_x = v[11];
		XFree(data);
		widen_span(&strut->left_start_y, &strut->left_end_y);
		widen_span(&strut->right_start_y, &strut->right_end_y);
		widen_span(&strut->top_start_x, &strut->top_end_x);
		widen_span(&strut->bottom_start_x, &strut->bottom_end_x);
		return 1;
	}
	if (data)
		XFree(data);
	data = NULL;

	if (atoms_get_property(dpy, w, atoms->net[NetWMStrut], XA_CARDINAL,
	                       &data, &nitems, &format) && format == 32 && nitems >= 4) {
		long *v = (long *)data;
		strut->left = v[0];
		strut->right = v[1];
		strut->top = v[2];
		strut->bottom = v[3];
		strut->left_start_y = strut->right_start_y = 0;
		strut->left_end_y = strut->right_end_y = INT_MAX;
		strut->top_start_x = strut->bottom_start_x = 0;
		strut->top_end_x = strut->bottom_end_x = INT_MAX;
		XFree(data);
		return 1;
	}
	if (data)
		XFree(data);
	return 0;
}

int ewmh_wants_fullscreen(Display *dpy, Window w, const Atoms *atoms)
{
	return atoms_has_property(dpy, w, atoms->net[NetWMState],
	                          atoms->net[NetWMStateFullscreen]);
}

void ewmh_set_fullscreen(Display *dpy, Window w, const Atoms *atoms, int on)
{
	unsigned char *data = NULL;
	unsigned long nitems = 0;
	int format = 0;
	Atom states[32];
	int count = 0;
	int present = 0;

	if (atoms_get_property(dpy, w, atoms->net[NetWMState], XA_ATOM,
	                       &data, &nitems, &format) && format == 32) {
		long *values = (long *)data;
		for (unsigned long i = 0; i < nitems && count < 31; i++) {
			if ((Atom)values[i] != atoms->net[NetWMStateFullscreen])
				states[count++] = (Atom)values[i];
			else
				present = 1;
		}
	}
	if (data)
		XFree(data);
	if ((on && present) || (!on && !present))
		return;
	if (on)
		states[count++] = atoms->net[NetWMStateFullscreen];
	if (count > 0)
		atoms_set_atoms(dpy, w, atoms->net[NetWMState], states, count);
	else
		atoms_delete(dpy, w, atoms->net[NetWMState]);
}

int ewmh_parse_state_message(const XClientMessageEvent *ev, const Atoms *atoms,
                            Atom *state, EwmhStateAction *action)
{
	Atom first, second, target = None;

	if (ev->message_type != atoms->net[NetWMState])
		return 0;
	first = (Atom)ev->data.l[1];
	second = (Atom)ev->data.l[2];
	if (first == atoms->net[NetWMStateFullscreen])
		target = first;
	else if (second == atoms->net[NetWMStateFullscreen])
		target = second;
	if (target == None)
		return 0;
	switch (ev->data.l[0]) {
	case 0: *action = EwmhStateClear; break;
	case 1: *action = EwmhStateSet; break;
	case 2: *action = EwmhStateToggle; break;
	default: return 0;
	}
	*state = target;
	return 1;
}

#include <stdio.h>
#include <string.h>

static int alloc_color(Display *dpy, const Borders *borders,
                       const char *spec, unsigned long *pixel)
{
	XColor color;

	if (!spec || !*spec)
		return 0;
	if (!XParseColor(dpy, borders->colormap, spec, &color))
		return 0;
	if (!XAllocColor(dpy, borders->colormap, &color))
		return 0;
	*pixel = color.pixel;
	return 1;
}

int borders_init(Borders *borders, Display *dpy, int screen, unsigned int width,
                 const char *focused, const char *unfocused)
{
	memset(borders, 0, sizeof(*borders));
	borders->colormap = DefaultColormap(dpy, screen);
	borders->width = width;

	if (alloc_color(dpy, borders, focused, &borders->focused)) {
		borders->focused_owned = 1;
	} else {
		fprintf(stderr, "lswm: cannot allocate focused border colour '%s'\n",
		        focused ? focused : "");
		borders->focused = WhitePixel(dpy, screen);
	}
	if (alloc_color(dpy, borders, unfocused, &borders->unfocused)) {
		borders->unfocused_owned = 1;
	} else {
		fprintf(stderr, "lswm: cannot allocate unfocused border colour '%s'\n",
		        unfocused ? unfocused : "");
		borders->unfocused = BlackPixel(dpy, screen);
	}
	return 0;
}

void borders_free(Borders *borders, Display *dpy)
{
	unsigned long pixels[2];
	int count = 0;

	if (borders->focused_owned)
		pixels[count++] = borders->focused;
	if (borders->unfocused_owned)
		pixels[count++] = borders->unfocused;
	if (count > 0)
		XFreeColors(dpy, borders->colormap, pixels, count, 0);
	borders->focused_owned = 0;
	borders->unfocused_owned = 0;
}

void borders_set_width(Borders *borders, unsigned int width)
{
	borders->width = width;
}

int borders_set_colors(Borders *borders, Display *dpy,
                       const char *focused, const char *unfocused)
{
	unsigned long new_focused = 0, new_unfocused = 0;

	if (!alloc_color(dpy, borders, focused, &new_focused))
		return -1;
	if (!alloc_color(dpy, borders, unfocused, &new_unfocused)) {
		XFreeColors(dpy, borders->colormap, &new_focused, 1, 0);
		return -1;
	}
	borders_free(borders, dpy);
	borders->focused = new_focused;
	borders->unfocused = new_unfocused;
	borders->focused_owned = 1;
	borders->unfocused_owned = 1;
	return 0;
}

int borders_is_argb(int depth)
{

	return depth == 32;
}

void borders_set_color(const Borders *borders, Display *dpy, Window w,
                       int focused, int argb)
{
	unsigned long pixel = focused ? borders->focused : borders->unfocused;

	if (argb)
		pixel |= 0xff000000UL;
	XSetWindowBorder(dpy, w, pixel);
}
