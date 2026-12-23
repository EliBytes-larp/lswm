#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/extensions/Xinerama.h>
#include <X11/Xft/Xft.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CLEANMASK(m) ((m) & ~(LockMask|Mod2Mask))
#define LENGTH(x) (sizeof(x)/sizeof((x)[0]))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,lo,hi) MIN(MAX((v),(lo)),(hi))
#define ABS(x) ((x) < 0 ? -(x) : (x))

enum { NetSupported, NetWMName, NetWMState, NetWMStateFullscreen, NetActiveWindow,
       NetWMWindowType, NetWMWindowTypeDialog, NetWMWindowTypeDock,
       NetClientList, NetCurrentDesktop, NetNumberOfDesktops,
       NetWMStrut, NetWorkarea, NetSupportingWMCheck, NetLSWMState, NetLSWMTags,
       NetWMWindowTypeDesktop, NetLast };
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMLast };

static const char *netnames[NetLast] = {
    "_NET_SUPPORTED", "_NET_WM_NAME", "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN",
    "_NET_ACTIVE_WINDOW", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DIALOG",
    "_NET_WM_WINDOW_TYPE_DOCK", "_NET_CLIENT_LIST", "_NET_CURRENT_DESKTOP",
    "_NET_NUMBER_OF_DESKTOPS", "_NET_WM_STRUT", "_NET_WORKAREA",
    "_NET_SUPPORTING_WM_CHECK", "_LSWM_STATE", "_LSWM_TAGS",
    "_NET_WM_WINDOW_TYPE_DESKTOP"
};
static const char *wmnames[WMLast] = {
    "WM_PROTOCOLS", "WM_DELETE_WINDOW", "WM_STATE", "WM_TAKE_FOCUS"
};

typedef union { int i; const char **v; } Arg;
typedef struct Client Client;
struct Client {
    int x, y, w, h, oldx, oldy, oldw, oldh, bw;
    int tags, mon, ignore_unmap, hidden, vw, ord;
    int isfloating, isfullscreen, oldfloating;
    Window win;
    char name[128];
    Client *next;
};
typedef struct {
    int x, y, w, h;
    int wx, wy, ww, wh;
    int tag, layout;
    float mfact;
    Client *clients, *sel, *tagssel[9];
    Window barwin;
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
            resizewin(const Arg *), togglefloating(const Arg *),
            togglefullscreen(const Arg *), togglebar(const Arg *), togglelayout(const Arg *),
            focusmon(const Arg *), tagmon(const Arg *), view(const Arg *), tag(const Arg *);

#include "config.h"

static Display *dpy;
static Window root, wmcheckwin;
static int screen, sw, sh, running = 1, reloading, scanning;
static int nmons, selmon;
static Atom net[NetLast], wm[WMLast];
static Monitor *mons;
static unsigned long normcol, selcol;
static Cursor defcurs;
static Atom utf8atom;
static XftFont *xfont;
static int bar_h;
static int showbar = 1;
static char lastsig[4096], extstatus[128];
static int statusdirty = 1;
static XftColor barbg_c, barfg_c, selbg_c, selfg_c, title_c, status_c, occ_c;
static char **gargv;

static void die(const char *s) { fprintf(stderr, "lswm: %s\n", s); exit(1); }
static void *ecalloc(size_t n, size_t s) {
    void *p = calloc(n, s);
    if (!p) die("calloc failed");
    return p;
}
static unsigned long getcolor(const char *s) {
    XColor c, d;
    return XAllocNamedColor(dpy, DefaultColormap(dpy, screen), s, &c, &d)
        ? c.pixel : WhitePixel(dpy, screen);
}
static int prophas(Window w, Atom prop, Atom val) {
    Atom da, *a = NULL; int di, ok = 0; unsigned long n, dl; unsigned char *p = NULL;
    if (XGetWindowProperty(dpy, w, prop, 0, 16, False, XA_ATOM,
                           &da, &di, &n, &dl, &p) == Success && p) {
        a = (Atom *)p;
        for (unsigned long i = 0; i < n; i++) if (a[i] == val) { ok = 1; break; }
        XFree(p);
    }
    return ok;
}
static void setprop(Window w, Atom p, Atom t, unsigned char *data, int n) {
    XChangeProperty(dpy, w, p, t, 32, PropModeReplace, data, n);
}
static void setlong(Window w, Atom p, Atom t, long v) {
    unsigned long d = (unsigned long)v;
    setprop(w, p, t, (unsigned char *)&d, 1);
}
static void setstate(Client *c, long state) {
    unsigned long data[2] = { (unsigned long)state, (unsigned long)None };
    setprop(c->win, wm[WMState], wm[WMState], (unsigned char *)data, 2);
}
static void saveclientstate(Client *c) {
    unsigned long d[10];
    int tag = 0, ord = c->ord;
    for (int i = 0; i < 9; i++) if (c->tags & (1 << i)) tag = i;
    if (!scanning) {
        ord = 0;
        for (Client *q = mons[c->mon].clients; q && q != c; q = q->next) ord++;
        c->ord = ord;
    }
    d[0] = (unsigned long)c->mon;
    d[1] = (unsigned long)tag;
    d[2] = (unsigned long)(long)c->x;
    d[3] = (unsigned long)(long)c->y;
    d[4] = (unsigned long)c->w;
    d[5] = (unsigned long)c->h;
    d[6] = (unsigned long)c->isfloating;
    d[7] = (unsigned long)c->isfullscreen;
    d[8] = (unsigned long)(c->vw >= 40 && c->vw <= 250 ? c->vw : 100);
    d[9] = (unsigned long)ord;
    setprop(c->win, net[NetLSWMState], XA_CARDINAL, (unsigned char *)d, 10);
}
static int readclientstate(Window w, long *d) {
    Atom da; int di; unsigned long n, dl, sn; unsigned char *p = NULL;
    memset(d, 0, 10 * sizeof(long));
    d[8] = 100;
    if (XGetWindowProperty(dpy, w, net[NetLSWMState], 0, 10, False, XA_CARDINAL,
                           &da, &di, &n, &dl, &p) != Success || !p || di != 32 || n < 8) {
        if (p) XFree(p);
        return 0;
    }
    sn = n < 10 ? n : 10;
    memcpy(d, p, (size_t)sn * sizeof(long));
    XFree(p);
    return 1;
}
static void savetags(void) {
    static long cache[35];
    static int cachelen;
    long d[35];
    int n, i;
    if (nmons < 1 || nmons > 16) return;
    n = 3 + 2 * nmons;
    d[0] = nmons; d[1] = selmon; d[2] = showbar;
    for (i = 0; i < nmons; i++) {
        float f = mons[i].mfact;
        uint32_t bits;
        d[3 + i] = mons[i].tag;
        memcpy(&bits, &f, sizeof(bits));
        d[3 + nmons + i] = (long)bits;
    }
    if (n == cachelen && !memcmp(d, cache, (size_t)n * sizeof(long))) return;
    memcpy(cache, d, (size_t)n * sizeof(long));
    cachelen = n;
    setprop(root, net[NetLSWMTags], XA_CARDINAL, (unsigned char *)d, n);
}
static void loadtags(void) {
    Atom da; int di; unsigned long n, dl; unsigned char *p = NULL;
    long d[35];
    int i, sn;
    if (!mons || nmons < 1) return;
    if (XGetWindowProperty(dpy, root, net[NetLSWMTags], 0, 35, False, XA_CARDINAL,
                           &da, &di, &n, &dl, &p) != Success || !p || di != 32 || n < 3) {
        if (p) XFree(p);
        return;
    }
    sn = (int)n < 35 ? (int)n : 35;
    memcpy(d, p, (size_t)sn * sizeof(long));
    XFree(p);
    if (d[0] < 1 || d[0] > 16 || sn < 3 + 2 * (int)d[0]) return;
    selmon = (int)d[1];
    if (selmon < 0) selmon = 0;
    if (selmon > nmons - 1) selmon = nmons - 1;
    showbar = d[2] ? 1 : 0;
    for (i = 0; i < (int)d[0] && i < nmons; i++) {
        float f;
        uint32_t bits = (uint32_t)d[3 + (int)d[0] + i];
        if (d[3 + i] >= 0 && d[3 + i] <= 8) mons[i].tag = (int)d[3 + i];
        memcpy(&f, &bits, sizeof(f));
        if (f >= 0.1f && f <= 0.9f) mons[i].mfact = f;
    }
}
static void sendmsg(Client *c, Atom a) {
    XEvent ev; memset(&ev, 0, sizeof(ev));
    ev.type = ClientMessage;
    ev.xclient.window = c->win;
    ev.xclient.message_type = wm[WMProtocols];
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = (long)a;
    ev.xclient.data.l[1] = (long)CurrentTime;
    XSendEvent(dpy, c->win, False, NoEventMask, &ev);
}
static Client *wintoclient(Window w) {
    for (int i = 0; i < nmons; i++)
        for (Client *c = mons[i].clients; c; c = c->next)
            if (c->win == w) return c;
    return NULL;
}
static Monitor *cmon(Client *c) { return &mons[c->mon]; }
static int visible(Client *c, Monitor *m) {
    return c->mon == (int)(m - mons) && (c->tags & (1 << m->tag));
}
static void hideclient(Client *c) {
    if (c->hidden) return;
    c->hidden = 1;
    c->ignore_unmap++;
    XUnmapWindow(dpy, c->win);
    setstate(c, IconicState);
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
static void setcurrentdesktop(void) {
    setlong(root, net[NetCurrentDesktop], XA_CARDINAL, mons[selmon].tag);
}

static void updateclientlist(void) {
    int n = 0, total;
    for (int i = 0; i < nmons; i++)
        for (Client *c = mons[i].clients; c; c = c->next) n++;
    total = n;
    Window *wins = ecalloc((size_t)(total > 0 ? total : 1), sizeof(Window));
    n = 0;
    for (int i = 0; i < nmons; i++)
        for (Client *c = mons[i].clients; c; c = c->next)
            if (n < total) wins[n++] = c->win;
    setprop(root, net[NetClientList], XA_WINDOW, (unsigned char *)wins, n);
    free(wins);
}
static void drawbars(void);
static void focus(Client *c) {
    Monitor *m = &mons[selmon];
    if (c && !visible(c, m)) c = NULL;
    if (!c && m->tagssel[m->tag] && visible(m->tagssel[m->tag], m)) c = m->tagssel[m->tag];
    if (!c && m->sel && visible(m->sel, m)) c = m->sel;
    if (!c) for (c = m->clients; c && !visible(c, m); c = c->next) {}
    if (m->sel && m->sel != c) XSetWindowBorder(dpy, m->sel->win, normcol);
    m->sel = c;
    if (c) {
        for (int i = 0; i < 9; i++) if (c->tags & (1 << i)) m->tagssel[i] = c;
        XSetWindowBorder(dpy, c->win, selcol);
        XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
        setlong(root, net[NetActiveWindow], XA_WINDOW, (long)c->win);
        if (prophas(c->win, wm[WMProtocols], wm[WMTakeFocus]))
            sendmsg(c, wm[WMTakeFocus]);
        if (c->isfloating || c->isfullscreen) XRaiseWindow(dpy, c->win);
        else if (m->layout == 1) {
            XRaiseWindow(dpy, c->win);
            for (Client *r = m->clients; r; r = r->next)
                if (visible(r, m) && (r->isfloating || r->isfullscreen)) XRaiseWindow(dpy, r->win);
        }
    } else {
        XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
        XDeleteProperty(dpy, root, net[NetActiveWindow]);
    }
    setcurrentdesktop();
    drawbars();
}
static void resizeclient(Client *c, int x, int y, int w, int h) {
    Monitor *m = cmon(c);
    int bw2 = 2 * (int)borderpx, bw;
    if (c->isfullscreen) {
        x = m->x; y = m->y; w = m->w; h = m->h;
    } else if (c->isfloating) {
        applysizehints(c, &w, &h);
        if (w > m->ww - bw2) w = m->ww - bw2;
        if (h > m->wh - bw2) h = m->wh - bw2;
        if (w < 80) w = 80;
        if (h < 50) h = 50;
        x = CLAMP(x, m->wx, m->wx + m->ww - bw2 - w);
        y = CLAMP(y, m->wy, m->wy + m->wh - bw2 - h);
    } else {
        w = MAX(w, 1); h = MAX(h, 1);
    }
    bw = c->isfullscreen ? 0 : (int)borderpx;
    if (c->bw != bw) { c->bw = bw; XSetWindowBorderWidth(dpy, c->win, (unsigned int)bw); }
    if (!c->isfullscreen)
        XSetWindowBorder(dpy, c->win, (mons[c->mon].sel == c && selmon == c->mon) ? selcol : normcol);
    if (c->x == x && c->y == y && c->w == w && c->h == h && c->bw == bw) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    XMoveResizeWindow(dpy, c->win, x, y, (unsigned int)w, (unsigned int)h);
    saveclientstate(c);
}
static void tile(Monitor *m) {
    unsigned int n = 0, i = 0;
    int oh = (int)gappoh, ih = (int)gappih, bw = (int)borderpx;
    int mw, sy, avail, rem, sumw = 0;
    for (Client *c = m->clients; c; c = c->next) {
        if (!visible(c, m) || c->isfloating || c->isfullscreen) continue;
        if (n > 0) sumw += (c->vw >= 40 && c->vw <= 250) ? c->vw : 100;
        n++;
    }
    if (!n) return;
    if (m->layout == 2) return;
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
static void arrange(Monitor *m) { tile(m); }
static void arrangemons(void) { for (int i = 0; i < nmons; i++) arrange(&mons[i]); }
static void showhide(Monitor *m) {
    for (Client *c = m->clients; c; c = c->next) {
        if (!visible(c, m)) {
            hideclient(c);
        } else if (c->hidden) {
            c->hidden = 0;
            XSetWindowBorderWidth(dpy, c->win, c->isfullscreen ? 0 : borderpx);
            XSetWindowBorder(dpy, c->win, (mons[c->mon].sel == c && selmon == c->mon) ? selcol : normcol);
            XMapWindow(dpy, c->win);
            setstate(c, NormalState);
            if (c->isfloating || c->isfullscreen) XRaiseWindow(dpy, c->win);
        } else if (c->isfullscreen) {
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
    if (!XftColorAllocName(dpy, DefaultVisual(dpy, screen),
                           DefaultColormap(dpy, screen), name, c))
        XftColorAllocName(dpy, DefaultVisual(dpy, screen),
                          DefaultColormap(dpy, screen), "#ffffff", c);
}
static int textw(const char *s) {
    XGlyphInfo e;
    XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)s, (int)strlen(s), &e);
    return (int)e.xOff;
}
static void drawtext(XftDraw *dr, XftColor *fg, int x, int y, const char *s) {
    XftDrawStringUtf8(dr, fg, xfont, x, y, (const XftChar8 *)s, (int)strlen(s));
}
static void fillrect(XftDraw *dr, XftColor *c, int x, int y, int w, int h) {
    if (w > 0 && h > 0) XftDrawRect(dr, c, x, y, (unsigned int)w, (unsigned int)h);
}
static void updatetitle(Client *c) {
    char **list = NULL;
    XTextProperty tp;
    int n = 0, got = 0;
    c->name[0] = '\0';
    if (XGetTextProperty(dpy, c->win, &tp, net[NetWMName]) && tp.value) {
        if (tp.encoding == utf8atom || tp.encoding == XA_STRING) {
            strncpy(c->name, (char *)tp.value, sizeof(c->name) - 1);
            got = 1;
        } else if (XmbTextPropertyToTextList(dpy, &tp, &list, &n) == Success && list && n > 0 && *list) {
            strncpy(c->name, list[0], sizeof(c->name) - 1);
            XFreeStringList(list);
            got = 1;
        }
        XFree(tp.value);
    }
    if (!got && XGetWMName(dpy, c->win, &tp) && tp.value && tp.nitems > 0) {
        if (tp.encoding == XA_STRING) {
            strncpy(c->name, (char *)tp.value, sizeof(c->name) - 1);
        } else if (XmbTextPropertyToTextList(dpy, &tp, &list, &n) == Success && list && n > 0 && *list) {
            strncpy(c->name, list[0], sizeof(c->name) - 1);
            XFreeStringList(list);
        }
        XFree(tp.value);
    }
    c->name[sizeof(c->name) - 1] = '\0';
    if (strlen(c->name) == sizeof(c->name) - 1) {
        size_t len = strlen(c->name);
        while (len > 0 && ((unsigned char)c->name[len - 1] & 0xC0) == 0x80) len--;
        c->name[len] = '\0';
    }
    if (!c->name[0]) strncpy(c->name, "lswm", sizeof(c->name) - 1);
}
static void refreshstatus(void) {
    XTextProperty tp;
    if (!statusdirty) return;
    statusdirty = 0;
    extstatus[0] = '\0';
    if (XGetWMName(dpy, root, &tp) && tp.value) {
        if ((tp.encoding == XA_STRING || tp.encoding == utf8atom) && tp.nitems > 0) {
            size_t n = (size_t)tp.nitems;
            if (n > sizeof(extstatus) - 1) n = sizeof(extstatus) - 1;
            memcpy(extstatus, tp.value, n);
            extstatus[n] = '\0';
            extstatus[strcspn(extstatus, "\r\n")] = '\0';
        }
        XFree(tp.value);
    }
}
static void drawbar(Monitor *m, const char *status) {
    Window win = m->barwin;
    XftDraw *dr;
    int W, H, x = 0, base;
    Client *c;
    if (!xfont || !win) return;
    W = m->w; H = bar_h;
    if (W <= 0 || H <= 0) return;
    dr = XftDrawCreate(dpy, win, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen));
    if (!dr) return;
    base = (int)barpad + xfont->ascent;
    m->modex = m->modew = 0;
    fillrect(dr, &barbg_c, 0, 0, W, H);
    for (int i = 0; i < 9; i++) {
        int occ = 0, gw = textw(tagicons[i]);
        int tw = gw + 2 * (int)barpad;
        int oh = H < 2 ? H : 2;
        if (tw < H) tw = H;
        for (Client *cl = m->clients; cl; cl = cl->next)
            if (cl->tags & (1 << i)) occ = 1;
        m->tagx[i] = x; m->tagw[i] = tw;
        if (i == m->tag) fillrect(dr, &selbg_c, x, 0, tw, H);
        else if (occ && oh > 0) fillrect(dr, &occ_c, x, bartop ? 0 : H - oh, tw, oh);
        drawtext(dr, i == m->tag ? &selfg_c : &barfg_c,
                 x + (tw - gw) / 2, base, tagicons[i]);
        x += tw;
    }
    c = (m->sel && m->sel->mon == (int)(m - mons) && visible(m->sel, m)) ? m->sel : NULL;
    {
        const char *mi = m->layout == 1 ? icon_mono : (m->layout == 2 ? icon_float : icon_tile);
        int mw = textw(mi) + 2 * (int)barpad;
        m->modex = x; m->modew = mw;
        fillrect(dr, &selbg_c, x, 0, mw, H);
        drawtext(dr, &selfg_c, x + (int)barpad, base, mi);
        x += mw;
    }
    {
        int swid = textw(status);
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
            drawtext(dr, &title_c, x + (int)barpad, base, title);
        }
        {
            const char *sp = status;
            int maxw = MAX(W - x - (int)barpad, 0);
            while (sp[0] && textw(sp) > maxw) { sp++; while ((*sp & 0xC0) == 0x80) sp++; }
            drawtext(dr, &status_c, W - textw(sp) - (int)barpad, base, sp);
        }
    }
    { int bl = (int)barborder < H ? (int)barborder : H;
      if (bl > 0) fillrect(dr, &selbg_c, 0, bartop ? H - bl : 0, W, bl); }
    XftDrawDestroy(dr);
}
static void drawbars(void) {
    char sig[4096] = "";
    int changed;
    if (!xfont) return;
    refreshstatus();
    snprintf(sig, sizeof(sig), "%d|%d|%s|", showbar, selmon, extstatus);
    for (int i = 0; i < nmons; i++) {
        Monitor *m = &mons[i];
        Client *c = (m->sel && m->sel->mon == i && visible(m->sel, m)) ? m->sel : NULL;
        int occ = 0, vfs = 0;
        char chunk[160];
        for (Client *cl = m->clients; cl; cl = cl->next) {
            occ |= cl->tags;
            if (cl->isfullscreen && visible(cl, m)) vfs = 1;
        }
        snprintf(chunk, sizeof(chunk), "%d,%d,%d,%d,%d,%s|", m->tag, occ,
                 c ? c->isfloating : 0, vfs, m->layout, c ? c->name : "");
        strncat(sig, chunk, sizeof(sig) - strlen(sig) - 1);
    }
    savetags();
    changed = strcmp(sig, lastsig);
    if (changed) {
        strncpy(lastsig, sig, sizeof(lastsig) - 1);
        lastsig[sizeof(lastsig) - 1] = '\0';
    }
    for (int i = 0; i < nmons; i++) {
        Monitor *m = &mons[i];
        int vfs = 0, want;
        if (!m->barwin) continue;
        for (Client *cl = m->clients; cl; cl = cl->next)
            if (cl->isfullscreen && visible(cl, m)) vfs = 1;
        want = showbar && !vfs;
        if (want != m->barmapped) {
            m->barmapped = want;
            if (want) { XMapWindow(dpy, m->barwin); XLowerWindow(dpy, m->barwin); }
            else XUnmapWindow(dpy, m->barwin);
            changed = 1;
        }
        if (want && changed) drawbar(m, extstatus);
    }
}
static void createbars(void) {
    if (!xfont) return;
    refreshstatus();
    lastsig[0] = '\0';
    for (int i = 0; i < nmons; i++) {
        Monitor *m = &mons[i];
        XSetWindowAttributes wa = {0};
        int y = bartop ? m->y : m->y + m->h - bar_h;
        int vfs = 0;
        if (m->barwin) XDestroyWindow(dpy, m->barwin);
        wa.override_redirect = True;
        wa.event_mask = ExposureMask | ButtonPressMask;
        wa.background_pixel = barbg_c.pixel;
        m->barwin = XCreateWindow(dpy, root, m->x, y, (unsigned int)m->w,
                                  (unsigned int)bar_h, 0, CopyFromParent,
                                  InputOutput, CopyFromParent,
                                  CWOverrideRedirect|CWEventMask|CWBackPixel, &wa);
        m->barmapped = 0; m->modex = m->modew = 0;
        memset(m->tagw, 0, sizeof(m->tagw));
        drawbar(m, extstatus);
        for (Client *cl = m->clients; cl; cl = cl->next)
            if (cl->isfullscreen && visible(cl, m)) vfs = 1;
        if (showbar && !vfs) { m->barmapped = 1; XMapWindow(dpy, m->barwin); XLowerWindow(dpy, m->barwin); }
    }
}
static void applystruts(void) {
    Window d1, d2, *wins = NULL; unsigned int num;
    int *sarr, *L, *R, *T, *B;
    for (int i = 0; i < nmons; i++) {
        mons[i].wx = mons[i].x; mons[i].wy = mons[i].y;
        mons[i].ww = mons[i].w; mons[i].wh = mons[i].h;
    }
    if (!XQueryTree(dpy, root, &d1, &d2, &wins, &num)) return;
    sarr = ecalloc((size_t)nmons * 4, sizeof(int));
    L = sarr; R = L + nmons; T = R + nmons; B = T + nmons;
    for (unsigned int i = 0; i < num; i++) {
        Atom da; int di; unsigned long n, dl; unsigned char *p = NULL; long *s;
        if (XGetWindowProperty(dpy, wins[i], net[NetWMStrut], 0, 4, False, XA_CARDINAL,
                               &da, &di, &n, &dl, &p) != Success || !p || n < 4) {
            if (p) XFree(p);
            continue;
        }
        s = (long *)p;
        for (int mi = 0; mi < nmons; mi++) {
            Monitor *m = &mons[mi];
            if (s[0] > 0 && m->x == 0 && (int)s[0] > L[mi]) L[mi] = (int)s[0];
            if (s[1] > 0 && m->x + m->w == sw && (int)s[1] > R[mi]) R[mi] = (int)s[1];
            if (s[2] > 0 && m->y == 0 && (int)s[2] > T[mi]) T[mi] = (int)s[2];
            if (s[3] > 0 && m->y + m->h == sh && (int)s[3] > B[mi]) B[mi] = (int)s[3];
        }
        XFree(p);
    }
    if (wins) XFree(wins);
    for (int mi = 0; mi < nmons; mi++) {
        Monitor *m = &mons[mi];
        m->wx = m->x + MAX(L[mi], 0); m->wy = m->y + MAX(T[mi], 0);
        m->ww = MAX(m->w - MAX(L[mi],0) - MAX(R[mi],0), 100);
        m->wh = MAX(m->h - MAX(T[mi],0) - MAX(B[mi],0), 100);
    }
    free(sarr);
    if (showbar) for (int i = 0; i < nmons; i++) {
        if (bartop) mons[i].wy += bar_h;
        mons[i].wh -= bar_h;
        if (mons[i].wh < 100) mons[i].wh = 100;
    }
    unsigned long *wa = ecalloc((size_t)nmons * 4, sizeof(unsigned long));
    for (int i = 0; i < nmons; i++) {
        wa[i*4+0] = (unsigned long)mons[i].wx; wa[i*4+1] = (unsigned long)mons[i].wy;
        wa[i*4+2] = (unsigned long)mons[i].ww; wa[i*4+3] = (unsigned long)mons[i].wh;
    }
    setprop(root, net[NetWorkarea], XA_CARDINAL, (unsigned char *)wa, nmons * 4);
    free(wa);
}
static void updategeom(void) {
    XineramaScreenInfo *info = NULL; int n = 0;
    if (XineramaIsActive(dpy)) info = XineramaQueryScreens(dpy, &n);
    Monitor *old = mons; int oldn = nmons;
    int cap = (info && n > 0) ? n : 1;
    Monitor *nm = ecalloc((size_t)cap, sizeof(Monitor));
    int cnt = 0;
    if (info) {
        for (int i = 0; i < n; i++) {
            if (info[i].width <= 0 || info[i].height <= 0) continue;
            int dup = 0;
            for (int j = 0; j < cnt; j++)
                if (nm[j].x == info[i].x_org && nm[j].y == info[i].y_org &&
                    nm[j].w == info[i].width && nm[j].h == info[i].height) dup = 1;
            if (dup) continue;
            Monitor *m = &nm[cnt];
            m->x = info[i].x_org; m->y = info[i].y_org;
            m->w = info[i].width;  m->h = info[i].height;
            if (m->x < 0) { m->w += m->x; m->x = 0; }
            if (m->y < 0) { m->h += m->y; m->y = 0; }
            if (m->x + m->w > sw) m->w = sw - m->x;
            if (m->y + m->h > sh) m->h = sh - m->y;
            if (m->w <= 0 || m->h <= 0) continue;
            m->wx = m->x; m->wy = m->y; m->ww = m->w; m->wh = m->h;
            m->tag   = (old && cnt < oldn) ? old[cnt].tag : 0;
            m->mfact = (old && cnt < oldn) ? old[cnt].mfact : mfact;
            m->clients = (old && cnt < oldn) ? old[cnt].clients : NULL;
            m->sel     = (old && cnt < oldn) ? old[cnt].sel : NULL;
            m->barwin  = (old && cnt < oldn) ? old[cnt].barwin : None;
            if (old && cnt < oldn)
                memcpy(m->tagssel, old[cnt].tagssel, sizeof(m->tagssel));
            cnt++;
        }
        XFree(info);
    }
    if (cnt == 0) {
        cnt = 1;
        nm[0].x = nm[0].wx = 0; nm[0].y = nm[0].wy = 0;
        nm[0].w = nm[0].ww = sw; nm[0].h = nm[0].wh = sh;
        nm[0].tag = (old && oldn > 0) ? old[0].tag : 0;
        nm[0].mfact = (old && oldn > 0) ? old[0].mfact : mfact;
        nm[0].clients = (old && oldn > 0) ? old[0].clients : NULL;
        nm[0].sel = (old && oldn > 0) ? old[0].sel : NULL;
        nm[0].barwin = (old && oldn > 0) ? old[0].barwin : None;
        if (old && oldn > 0)
            memcpy(nm[0].tagssel, old[0].tagssel, sizeof(nm[0].tagssel));
    }
    if (selmon >= cnt) selmon = cnt - 1;
    if (selmon < 0) selmon = 0;
    for (int i = cnt; old && i < oldn; i++) {
        if (old[i].barwin) XDestroyWindow(dpy, old[i].barwin);
        Client *c = old[i].clients;
        while (c) {
            Client *nx = c->next;
            c->mon = selmon; c->tags = 1 << nm[selmon].tag;
            c->next = nm[selmon].clients; nm[selmon].clients = c;
            saveclientstate(c);
            c = nx;
        }
    }
    free(old);
    mons = nm; nmons = cnt;
    loadtags();
    applystruts();
    createbars();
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
        setlong(c->win, net[NetWMState], XA_ATOM, (long)net[NetWMStateFullscreen]);
        resizeclient(c, c->x, c->y, c->w, c->h);
        if (visible(c, cmon(c))) { c->hidden = 0; XRaiseWindow(dpy, c->win); }
    } else {
        c->isfullscreen = 0; c->isfloating = c->oldfloating;
        XDeleteProperty(dpy, c->win, net[NetWMState]);
        resizeclient(c, c->oldx, c->oldy, c->oldw, c->oldh);
    }
    if (!visible(c, cmon(c))) hideclient(c);
    else c->hidden = 0;
    drawbars();
}
static int isfixed(Window w) {
    XSizeHints h; long m;
    return XGetWMNormalHints(dpy, w, &h, &m) && (h.flags & PMinSize) &&
           (h.flags & PMaxSize) && h.min_width == h.max_width &&
           h.min_height == h.max_height;
}
static void manage(Window w, XWindowAttributes *wa) {
    Monitor *m = &mons[selmon];
    if (prophas(w, net[NetWMWindowType], net[NetWMWindowTypeDock])) {
        XMapWindow(dpy, w);
        XSelectInput(dpy, w, PropertyChangeMask);
        applystruts(); arrangemons();
        return;
    }
    if (prophas(w, net[NetWMWindowType], net[NetWMWindowTypeDesktop])) {
        XMapWindow(dpy, w);
        XLowerWindow(dpy, w);
        return;
    }
    Client *c = ecalloc(1, sizeof(Client));
    Window trans = None;
    c->win = w;
    c->x = wa->x; c->y = wa->y; c->w = wa->width; c->h = wa->height;
    c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h;
    c->bw = (int)borderpx;
    c->vw = 100;
    c->mon = selmon;
    c->tags = 1 << m->tag;
    int restored = 0;
    {
        long d[10];
        if (readclientstate(c->win, d)) {
            restored = 1;
            if (d[0] >= 0 && d[0] < nmons) c->mon = (int)d[0];
            if (d[1] >= 0 && d[1] <= 8) c->tags = 1 << (int)d[1];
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
    XSetWindowBorderWidth(dpy, w, borderpx);
    XSetWindowBorder(dpy, w, normcol);
    XSelectInput(dpy, w, FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
    XGrabButton(dpy, AnyButton, AnyModifier, w, False, ButtonPressMask,
                GrabModeSync, GrabModeSync, None, None);
    if (!restored && XGetTransientForHint(dpy, w, &trans) && trans) c->isfloating = 1;
    if (!restored && (prophas(w, net[NetWMWindowType], net[NetWMWindowTypeDialog]) || isfixed(w)))
        c->isfloating = 1;
    if (prophas(w, net[NetWMState], net[NetWMStateFullscreen])) {
        c->isfullscreen = 1; c->isfloating = 1; c->oldfloating = 0;
    }
    attach(c);
    setstate(c, NormalState);
    XMapWindow(dpy, w);
    if (c->isfullscreen && (!restored || visible(c, &mons[c->mon]))) {
        resizeclient(c, c->x, c->y, c->w, c->h);
        XRaiseWindow(dpy, w);
        setlong(w, net[NetWMState], XA_ATOM, (long)net[NetWMStateFullscreen]);
    } else if (c->isfloating && restored) {
        if (visible(c, &mons[c->mon])) {
            XMoveWindow(dpy, w, c->x, c->y);
            XRaiseWindow(dpy, w);
        }
    } else if (c->isfloating) {
        int bw2 = 2 * (int)borderpx;
        int cw = c->w, ch = c->h;
        if (cw > m->ww - bw2) cw = m->ww - bw2;
        if (ch > m->wh - bw2) ch = m->wh - bw2;
        applysizehints(c, &cw, &ch);
        if (cw > m->ww - bw2) cw = m->ww - bw2;
        if (ch > m->wh - bw2) ch = m->wh - bw2;
        resizeclient(c, CLAMP(m->wx + (m->ww - cw - bw2) / 2, m->wx, m->wx + m->ww - bw2 - cw),
                        CLAMP(m->wy + (m->wh - ch - bw2) / 2, m->wy, m->wy + m->wh - bw2 - ch), cw, ch);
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
        setstate(c, WithdrawnState);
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
static void handle(XEvent *e);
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
        else if (ev->atom == net[NetWMStrut]) { applystruts(); arrangemons(); }
        return;
    }
    if (ev->atom == XA_WM_NAME || ev->atom == net[NetWMName]) { updatetitle(c); drawbars(); }
    if (ev->atom == net[NetWMState]) {
        int fs = prophas(c->win, net[NetWMState], net[NetWMStateFullscreen]);
        if (fs != c->isfullscreen) { setfullscreen(c, fs); arrange(cmon(c)); }
    }
    if (ev->atom == net[NetWMWindowType] && !c->isfloating &&
        prophas(c->win, net[NetWMWindowType], net[NetWMWindowTypeDialog])) {
        Monitor *m = cmon(c);
        int bw2 = 2 * (int)borderpx;
        int cw = c->w, ch = c->h;
        applysizehints(c, &cw, &ch);
        if (cw > m->ww - bw2) cw = m->ww - bw2;
        if (ch > m->wh - bw2) ch = m->wh - bw2;
        c->isfloating = 1;
        resizeclient(c, m->wx + (m->ww - cw - bw2) / 2,
                        m->wy + (m->wh - ch - bw2) / 2, cw, ch);
        arrange(m);
        drawbars();
    }
}
static void onunmapnotify(XEvent *e) {
    XUnmapEvent *ev = &e->xunmap;
    Client *c;
    if (ev->event != root && ev->send_event == False)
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
    if (!c) return;
    if (cme->message_type == net[NetActiveWindow]) {
        if (!visible(c, cmon(c))) return;
        selmon = c->mon;
        focus(c);
        return;
    }
    if (cme->message_type != net[NetWMState]) return;
    if ((Atom)cme->data.l[1] != net[NetWMStateFullscreen] &&
        (Atom)cme->data.l[2] != net[NetWMStateFullscreen]) return;
    if (cme->data.l[0] == 1) setfullscreen(c, 1);
    else if (cme->data.l[0] == 0) setfullscreen(c, 0);
    else if (cme->data.l[0] == 2) setfullscreen(c, !c->isfullscreen);
    else return;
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
    Client *c;
    for (int i = 0; i < nmons; i++) {
        if (ev->window != mons[i].barwin) continue;
        if (CLEANMASK(ev->state) != 0 || ev->button != Button1) return;
        if (mons[i].modew && ev->x >= mons[i].modex && ev->x < mons[i].modex + mons[i].modew) {
            if (selmon != i) { if (mons[selmon].sel) XSetWindowBorder(dpy, mons[selmon].sel->win, normcol); selmon = i; focus(NULL); }
            togglelayout(NULL);
        } else {
            for (int t = 0; t < 9; t++) {
                if (mons[i].tagw[t] && ev->x >= mons[i].tagx[t] && ev->x < mons[i].tagx[t] + mons[i].tagw[t]) {
                    Arg a = { .i = t };
                    if (selmon != i && mons[selmon].sel) XSetWindowBorder(dpy, mons[selmon].sel->win, normcol);
                    selmon = i; view(&a);
                    break;
                }
            }
        }
        return;
    }
    c = wintoclient(ev->window);
    if (!c) return;
    if (selmon != c->mon) { if (mons[selmon].sel) XSetWindowBorder(dpy, mons[selmon].sel->win, normcol); selmon = c->mon; focus(c); }
    if (CLEANMASK(ev->state) != MOD || (ev->button != Button1 && ev->button != Button3)) {
        focus(c);
        XAllowEvents(dpy, ReplayPointer, CurrentTime);
        return;
    }
    if (c->isfullscreen) { focus(c); XAllowEvents(dpy, ReplayPointer, CurrentTime); return; }
    Monitor *m = cmon(c);
    if (!c->isfloating) { c->isfloating = 1; arrange(m); drawbars(); }
    XRaiseWindow(dpy, c->win);
    Window cw = c->win;
    int ox = c->x, oy = c->y, ow = c->w, oh = c->h;
    int sx = ev->x_root, sy = ev->y_root, button = ev->button;
    XGrabPointer(dpy, root, False, ButtonPressMask|ButtonReleaseMask|PointerMotionMask,
                 GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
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
        c->mon = nm; c->tags = 1 << mons[nm].tag;
        attach(c); selmon = nm;
        saveclientstate(c);
        arrangemons(); focus(c);
    }
}
static void handle(XEvent *e) {
    switch (e->type) {
    case MapRequest: onmaprequest(e); break;
    case ConfigureRequest: onconfigurerequest(e); break;
    case ConfigureNotify: onconfigurenotify(e); break;
    case PropertyNotify: onpropertynotify(e); break;
    case UnmapNotify: onunmapnotify(e); break;
    case DestroyNotify: ondestroynotify(e); break;
    case ClientMessage: onclientmessage(e); break;
    case KeyPress: onkeypress(e); break;
    case ButtonPress: onbuttonpress(e); break;
    case FocusIn: onfocusin(e); break;
    case Expose: onexpose(e); break;
    case MappingNotify:
        XRefreshKeyboardMapping(&e->xmapping);
        grabkeys();
        break;
    default: break;
    }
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
            if (c->x < cur->x + cur->w && cur->x < c->x + c->w &&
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
        int bw2 = 2 * (int)borderpx;
        int w = MAX(m->ww * 2 / 3, 200);
        int h = MAX(m->wh * 2 / 3, 150);
        applysizehints(c, &w, &h);
        if (w > m->ww - bw2) w = m->ww - bw2;
        if (h > m->wh - bw2) h = m->wh - bw2;
        resizeclient(c, m->wx + (m->ww - w - bw2) / 2,
                        m->wy + (m->wh - h - bw2) / 2, w, h);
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
        _exit(127);
    }
}
static void killclient(const Arg *a) {
    (void)a;
    Client *c = mons[selmon].sel;
    if (!c) return;
    if (prophas(c->win, wm[WMProtocols], wm[WMDelete])) sendmsg(c, wm[WMDelete]);
    else XKillClient(dpy, c->win);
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
    lastsig[0] = '\0';
    drawbars();
}
static void togglelayout(const Arg *a) {
    (void)a;
    Monitor *m = &mons[selmon];
    m->layout = (m->layout + 1) % 3;
    arrange(m);
    focus(NULL);
    drawbars();
}
static void focusmon(const Arg *a) {
    Monitor *old;
    if (nmons <= 1) return;
    old = &mons[selmon];
    if (old->sel) XSetWindowBorder(dpy, old->sel->win, normcol);
    selmon = (selmon + a->i + nmons) % nmons;
    focus(NULL);
}
static void tagmon(const Arg *a) {
    Client *c = mons[selmon].sel;
    int old, ni;
    if (!c || nmons <= 1) return;
    old = selmon; ni = (selmon + a->i + nmons) % nmons;
    if (mons[old].sel) XSetWindowBorder(dpy, mons[old].sel->win, normcol);
    detach(c);
    c->mon = ni; c->tags = 1 << mons[ni].tag;
    attach(c); selmon = ni;
    saveclientstate(c);
    if (mons[old].sel == c) mons[old].sel = NULL;
    arrange(&mons[old]); arrange(&mons[ni]);
    showhideall(); focus(c);
}
static void view(const Arg *a) {
    if ((unsigned int)a->i > 8 || a->i == mons[selmon].tag) return;
    mons[selmon].tag = a->i;
    arrange(&mons[selmon]); showhideall(); focus(NULL);
}
static void tag(const Arg *a) {
    Client *c = mons[selmon].sel;
    if (!c || (unsigned int)a->i > 8 || c->tags == (1 << a->i)) return;
    c->tags = 1 << a->i;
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
        Atom da; int di; unsigned long n, dl; unsigned char *p = NULL;
        Client *ac = NULL;
        if (XGetWindowProperty(dpy, root, net[NetActiveWindow], 0, 1, False, XA_WINDOW,
                               &da, &di, &n, &dl, &p) == Success && p && n)
            ac = wintoclient(*(Window *)p);
        if (p) XFree(p);
        if (ac) selmon = ac->mon;
        focus(ac);
    }
}
static void setup(void) {
    screen = DefaultScreen(dpy);
    root = RootWindow(dpy, screen);
    sw = DisplayWidth(dpy, screen);
    sh = DisplayHeight(dpy, screen);
    normcol = getcolor(col_norm);
    selcol = getcolor(col_sel);
    for (int i = 0; i < NetLast; i++) net[i] = XInternAtom(dpy, netnames[i], False);
    for (int i = 0; i < WMLast; i++) wm[i] = XInternAtom(dpy, wmnames[i], False);
    utf8atom = XInternAtom(dpy, "UTF8_STRING", False);
    defcurs = XCreateFontCursor(dpy, XC_left_ptr);
    XDefineCursor(dpy, root, defcurs);
    xfont = font[0] ? XftFontOpenName(dpy, screen, font) : NULL;
    if (!xfont) xfont = XftFontOpenName(dpy, screen, "monospace");
    if (!xfont) xfont = XftFontOpenName(dpy, screen, "fixed");
    if (xfont) {
        bar_h = xfont->ascent + xfont->descent + 2 * (int)barpad;
        allocxft(&barbg_c, col_bg);
        allocxft(&barfg_c, col_fg);
        allocxft(&selbg_c, col_sel);
        allocxft(&selfg_c, col_selfg);
        allocxft(&title_c, col_title);
        allocxft(&status_c, col_status);
        allocxft(&occ_c, col_occ);
    }
    updategeom();
    XSetWindowAttributes wa = {0};
    wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask|
                    StructureNotifyMask|PropertyChangeMask;
    XChangeWindowAttributes(dpy, root, CWEventMask, &wa);
    wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
    setlong(wmcheckwin, net[NetSupportingWMCheck], XA_WINDOW, (long)wmcheckwin);
    XChangeProperty(dpy, wmcheckwin, net[NetWMName], utf8atom, 8,
                    PropModeReplace, (unsigned char *)"lswm", 4);
    setlong(root, net[NetSupportingWMCheck], XA_WINDOW, (long)wmcheckwin);
    setprop(root, net[NetSupported], XA_ATOM, (unsigned char *)net, NetLast);
    setlong(root, net[NetNumberOfDesktops], XA_CARDINAL, 9);
    setcurrentdesktop();

    grabkeys();
    XFlush(dpy);
}
static void cleanup(void) {
    for (int i = 0; i < nmons; i++) {
        if (mons[i].barwin) XDestroyWindow(dpy, mons[i].barwin);
        Client *c = mons[i].clients;
        while (c) { Client *nx = c->next; free(c); c = nx; }
    }
    free(mons); mons = NULL; nmons = 0;
    XUngrabKey(dpy, AnyKey, AnyModifier, root);
    if (defcurs) XFreeCursor(dpy, defcurs);
    if (xfont) XftFontClose(dpy, xfont);
    if (wmcheckwin) XDestroyWindow(dpy, wmcheckwin);
    XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
    if (!reloading) XDeleteProperty(dpy, root, net[NetActiveWindow]);
    XSelectInput(dpy, root, NoEventMask);
    XSync(dpy, False);
    XCloseDisplay(dpy);
    dpy = NULL;
}
static void run(void) {
    XEvent ev;
    while (running) { XNextEvent(dpy, &ev); handle(&ev); }
}
int main(int argc, char **argv) {
    (void)argc;
    gargv = argv;
    signal(SIGCHLD, SIG_IGN);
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
        ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
        if (n > 0) {
            const char *suf = " (deleted)";
            size_t len;
            self[n] = '\0';
            len = strlen(self);
            if (len > strlen(suf) && !strcmp(self + len - strlen(suf), suf))
                self[len - strlen(suf)] = '\0';
            execv(self, gargv);
        }
        execvp(gargv[0], gargv);
        die("cannot re-exec for reload");
    }
    return 0;
}
