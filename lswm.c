#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/extensions/Xinerama.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define CLEANMASK(mask) ((mask) & ~(LockMask|Mod2Mask))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,lo,hi) MIN(MAX((v),(lo)),(hi))

enum { NetSupported, NetWMName, NetWMState, NetWMStateFullscreen, NetActiveWindow,
       NetWMWindowType, NetWMWindowTypeDialog, NetWMWindowTypeDock, NetClientList, NetCurrentDesktop,
       NetNumberOfDesktops, NetSupportingWMCheck, NetWMStrut, NetWMStrutPartial, NetWorkarea, NetWMCheck, NetLast };
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMLast };

typedef union { int i; float f; const char **v; } Arg;
typedef struct Client Client;
struct Client {
    char name[256];
    int x,y,w,h,oldx,oldy,oldw,oldh,bw;
    int tags;
    int isfloating, isfullscreen, oldfloating;
    int mon;
    int ignore_unmap;
    float cfact;
    Window win;
    Client *next;
    Client *snext;
};
typedef struct {
    int x,y,w,h;
    int wx,wy,ww,wh;
    int tag;
    float mfact;
    int layout;
    Client *clients;
    Client *sel;
} Monitor;
typedef struct {
    unsigned int mod;
    KeySym keysym;
    void (*func)(const Arg *);
    Arg arg;
} Key;

static void spawncmd(const Arg *a);
static void killclient(const Arg *a);
static void quitwm(const Arg *a);
static void focusdir(const Arg *a);
static void movewindir(const Arg *a);
static void resizewin(const Arg *a);
static void togglefloating(const Arg *a);
static void togglefullscreen(const Arg *a);
static void focusmonnext(const Arg *a);
static void focusmonprev(const Arg *a);
static void tagmonnext(const Arg *a);
static void tagmonprev(const Arg *a);
static void view(const Arg *a);
static void tag(const Arg *a);

#include "config.h"

static Display *dpy;
static Window root, wmcheckwin;
static int screen;
static int sw, sh;
static int running = 1;
static int (*xerrorxlib)(Display *, XErrorEvent *);
static Atom netatom[NetLast], wmatom[WMLast];
static Monitor *mons;
static int nmons;
static int selmon;
static int skip_enter = 0;
static int saved_px = -1, saved_py = -1;
static int scanning = 0;
static Cursor cur_norm, cur_move, cur_resize;
static Client *clients_all;
static unsigned long normcol, selcol, bgcol;

static void die(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}
static void *ecalloc(size_t n, size_t s) {
    void *p = calloc(n, s);
    if (!p) die("calloc failed");
    return p;
}
static unsigned long getcolor(const char *s) {
    XColor c, d;
    if (!XAllocNamedColor(dpy, DefaultColormap(dpy, screen), s, &c, &d))
        return WhitePixel(dpy, screen);
    return c.pixel;
}
static int hasatom(Window w, Atom a) {
    Atom *as = NULL, da;
    int di, ok = 0;
    unsigned long n, dl;
    unsigned char *p = NULL;
    if (XGetWindowProperty(dpy, w, wmatom[WMProtocols], 0, 32, False, XA_ATOM, &da, &di, &n, &dl, &p) == Success && p) {
        as = (Atom *)p;
        for (unsigned long i = 0; i < n; i++) if (as[i] == a) { ok = 1; break; }
        XFree(p);
    }
    return ok;
}
static void sigchld(int unused) {
    (void)unused;
    while (waitpid(-1, NULL, WNOHANG) > 0) {}
}
static void install_sigchld(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigchld;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_NOCLDSTOP | SA_RESTART;
    sigaction(SIGCHLD, &sa, NULL);
}
static Client *wintoclient(Window w) {
    for (Client *c = clients_all; c; c = c->snext) if (c->win == w) return c;
    return NULL;
}
static Monitor *clientmon(Client *c) {
    if (c && c->mon >= 0 && c->mon < nmons) return &mons[c->mon];
    return &mons[selmon];
}
static int isvisible(Client *c, Monitor *m) {
    return c->mon == (m - mons) && ((c->tags & (1 << m->tag)) != 0);
}
static void updatetitle(Client *c) {
    char **list = NULL;
    XTextProperty tp;
    int n = 0;
    c->name[0] = '\0';
    if (XGetWMName(dpy, c->win, &tp) && tp.value && tp.nitems > 0) {
        if (tp.encoding == XA_STRING) {
            strncpy(c->name, (char *)tp.value, sizeof(c->name)-1);
        } else if (XmbTextPropertyToTextList(dpy, &tp, &list, &n) == Success && list && n > 0 && *list) {
            strncpy(c->name, list[0], sizeof(c->name)-1);
            XFreeStringList(list);
        }
        c->name[sizeof(c->name)-1] = '\0';
        if (tp.value) XFree(tp.value);
    }
    if (!c->name[0]) strncpy(c->name, "lswm", sizeof(c->name)-1);
}
static void setclientstate(Client *c, long state) {
    unsigned long data[2];
    data[0] = (unsigned long)state;
    data[1] = (unsigned long)None;
    XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32, PropModeReplace, (unsigned char *)data, 2);
}
static void sendconfigure(Client *c) {
    XConfigureEvent ce;
    ce.type = ConfigureNotify;
    ce.display = dpy;
    ce.event = c->win;
    ce.window = c->win;
    ce.x = c->x;
    ce.y = c->y;
    ce.width = c->w;
    ce.height = c->h;
    ce.border_width = c->bw;
    ce.above = None;
    ce.override_redirect = False;
    XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}
static void applysizehints(Client *c, int *w, int *h) {
    XSizeHints hint;
    long msize;
    int basew = 0, baseh = 0, minw = 10, minh = 10, maxw = 0, maxh = 0;
    int incw = 0, inch = 0;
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
    if (*w < minw) *w = minw;
    if (*h < minh) *h = minh;
    if (maxw > 0 && *w > maxw) *w = maxw;
    if (maxh > 0 && *h > maxh) *h = maxh;
    if (incw > 0 && *w > basew) *w = basew + ((*w - basew) / incw) * incw;
    if (inch > 0 && *h > baseh) *h = baseh + ((*h - baseh) / inch) * inch;
    if (*w < 10) *w = 10;
    if (*h < 10) *h = 10;
}
static void updateclientlist(void) {
    Window *wins = NULL;
    int n = 0;
    for (Client *c = clients_all; c; c = c->snext) n++;
    wins = ecalloc((size_t)(n > 0 ? n : 1), sizeof(Window));
    n = 0;
    for (Client *c = clients_all; c; c = c->snext) wins[n++] = c->win;
    XChangeProperty(dpy, root, netatom[NetClientList], XA_WINDOW, 32, PropModeReplace, (unsigned char *)wins, n);
    free(wins);
}
static void setcurrentdesktop(void) {
    unsigned long data[1];
    data[0] = (unsigned long)mons[selmon].tag;
    XChangeProperty(dpy, root, netatom[NetCurrentDesktop], XA_CARDINAL, 32, PropModeReplace, (unsigned char *)data, 1);
}
static void setdesktopnames(void) {
    unsigned long data[1];
    data[0] = 9;
    XChangeProperty(dpy, root, netatom[NetNumberOfDesktops], XA_CARDINAL, 32, PropModeReplace, (unsigned char *)data, 1);
}
static void setactivewindow(Window w) {
    unsigned long data[1];
    data[0] = (unsigned long)w;
    XChangeProperty(dpy, root, netatom[NetActiveWindow], XA_WINDOW, 32, PropModeReplace, (unsigned char *)data, 1);
}
static void clearactivewindow(void) {
    XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
}
static void detach(Client *c) {
    Monitor *m = clientmon(c);
    Client **tc;
    for (tc = &m->clients; *tc && *tc != c; tc = &(*tc)->next) {}
    if (*tc) *tc = c->next;
    c->next = NULL;
}
static void attach(Client *c) {
    Monitor *m = clientmon(c);
    c->next = m->clients;
    m->clients = c;
}
static void detachglobal(Client *c) {
    Client **tc;
    for (tc = &clients_all; *tc && *tc != c; tc = &(*tc)->snext) {}
    if (*tc) *tc = c->snext;
    c->snext = NULL;
}
static void attachglobal(Client *c) {
    c->snext = clients_all;
    clients_all = c;
}
static void focus(Client *c) {
    Monitor *m = &mons[selmon];
    if (c && !isvisible(c, m)) c = NULL;
    if (!c) {
        for (c = m->clients; c && !isvisible(c, m); c = c->next) {}
    }
    if (m->sel && m->sel != c) {
        XSetWindowBorder(dpy, m->sel->win, normcol);
        XGrabButton(dpy, AnyButton, AnyModifier, m->sel->win, False, ButtonPressMask, GrabModeSync, GrabModeSync, None, None);
    }
    m->sel = c;
    if (c) {
        c->mon = m - mons;
        selmon = c->mon;
        XSetWindowBorder(dpy, c->win, selcol);
        XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
        setactivewindow(c->win);
        if (hasatom(c->win, wmatom[WMTakeFocus])) {
            XEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.type = ClientMessage;
            ev.xclient.window = c->win;
            ev.xclient.message_type = wmatom[WMProtocols];
            ev.xclient.format = 32;
            ev.xclient.data.l[0] = (long)wmatom[WMTakeFocus];
            ev.xclient.data.l[1] = (long)CurrentTime;
            XSendEvent(dpy, c->win, False, NoEventMask, &ev);
        }
    } else {
        XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
        clearactivewindow();
    }
    setcurrentdesktop();
}
static void restack(Monitor *m) {
    XWindowChanges wc;
    Client *c;
    XEvent ev;
    if (!m->sel) return;
    if (m->sel->isfloating || m->layout == 1)
        XRaiseWindow(dpy, m->sel->win);
    wc.stack_mode = Below;
    wc.sibling = m->sel->win;
    for (c = m->clients; c; c = c->next) {
        if (!isvisible(c, m)) continue;
        if (c == m->sel) continue;
        if (c->isfloating || m->layout == 1) continue;
        XConfigureWindow(dpy, c->win, CWSibling|CWStackMode, &wc);
        wc.sibling = c->win;
    }
    while (XCheckMaskEvent(dpy, EnterWindowMask, &ev)) {}
}
static void arrange(Monitor *m);
static void resizeclient(Client *c, int x, int y, int w, int h) {
    Monitor *m = clientmon(c);
    int oldw = c->w, oldh = c->h;
    if (c->isfloating || c->isfullscreen) applysizehints(c, &w, &h);
    if (c->isfloating && !c->isfullscreen) {
        int maxw = m->ww - 2 * (int)borderpx;
        int maxh = m->wh - 2 * (int)borderpx;
        if (w > maxw) w = maxw;
        if (h > maxh) h = maxh;
        if (w < 80) w = 80;
        if (h < 50) h = 50;
        if (x < m->wx) x = m->wx;
        if (y < m->wy) y = m->wy;
        if (x + w + 2 * (int)borderpx > m->wx + m->ww) x = m->wx + m->ww - w - 2 * (int)borderpx;
        if (y + h + 2 * (int)borderpx > m->wy + m->wh) y = m->wy + m->wh - h - 2 * (int)borderpx;
        if (x < m->wx) x = m->wx;
        if (y < m->wy) y = m->wy;
    } else {
        if (w < 40) w = 40;
        if (h < 40) h = 40;
    }
    if (c->x == x && c->y == y && c->w == w && c->h == h) return;
    c->x = x; c->y = y; c->w = w; c->h = h;
    XMoveResizeWindow(dpy, c->win, c->x, c->y, (unsigned int)c->w, (unsigned int)c->h);
    if (oldw != c->w || oldh != c->h) sendconfigure(c);
}
static void tile(Monitor *m) {
    unsigned int i = 0, n = 0, mw;
    unsigned int oh = gappoh, ih = gappih;
    int stacky, sh_total;
    float sf = 0.0f;
    Client *c;
    for (c = m->clients; c; c = c->next) if (isvisible(c, m) && !c->isfloating && !c->isfullscreen) n++;
    if (n == 0) return;
    if (n > 5) {
        unsigned int cols = 2, rows, r, col, row;
        while (cols * cols < n) cols++;
        rows = (n + cols - 1) / cols;
        for (c = m->clients, i = 0; c; c = c->next) {
            if (!isvisible(c, m) || c->isfloating || c->isfullscreen) continue;
            col = i % cols; row = i / cols;
            r = (row == rows - 1) ? (n - row * cols) : cols;
            {
                int cw = ((int)m->ww - 2*(int)oh - (int)(r - 1)*(int)ih) / (int)r - 2*(int)borderpx;
                int ch = ((int)m->wh - 2*(int)oh - (int)(rows - 1)*(int)ih) / (int)rows - 2*(int)borderpx;
                int cx = m->wx + (int)oh + (int)col * (cw + 2*(int)borderpx + (int)ih);
                int cy = m->wy + (int)oh + (int)row * (ch + 2*(int)borderpx + (int)ih);
                if (cw < 40) cw = 40;
                if (ch < 40) ch = 40;
                resizeclient(c, cx, cy, cw, ch);
            }
            i++;
        }
        return;
    }
    mw = (n > 1) ? (unsigned int)(m->ww * m->mfact) : (unsigned int)(m->ww - 2 * oh);
    for (c = m->clients; c; c = c->next) if (isvisible(c, m) && !c->isfloating && !c->isfullscreen && ++i > 1) sf += c->cfact;
    i = 0;
    stacky = m->wy + (int)oh;
    sh_total = m->wh - 2 * (int)oh - (int)(n > 1 ? (n - 2) * ih : 0);
    for (c = m->clients; c; c = c->next) {
        if (!isvisible(c, m) || c->isfloating || c->isfullscreen) continue;
        if (i == 0) {
            unsigned int cw = (n == 1 ? (unsigned int)m->ww - 2*oh : mw - oh) - 2*(unsigned int)borderpx;
            unsigned int ch = (unsigned int)m->wh - 2*oh - 2*(unsigned int)borderpx;
            resizeclient(c, m->wx + (int)oh, m->wy + (int)oh, (int)cw, (int)ch);
        } else {
            int rem = (int)n - (int)i;
            int cw = (int)m->ww - (int)mw - (int)ih - (int)oh - 2*(int)borderpx;
            int ch;
            if (i == n - 1) ch = m->wy + m->wh - (int)oh - stacky;
            else ch = (int)((sh_total - (rem - 1) * (int)ih) * (c->cfact / (sf > 0.0f ? sf : 1.0f)));
            if (ch < 60) ch = 60;
            if (stacky + ch > m->wy + m->wh - (int)oh - (rem - 1) * 60) ch = m->wy + m->wh - (int)oh - stacky - (rem - 1) * 60;
            if (ch < 60) ch = 60;
            resizeclient(c, m->wx + (int)mw + (int)ih, stacky, cw, ch - 2*(int)borderpx);
            stacky += ch + (int)ih;
            sf -= c->cfact;
            sh_total -= ch;
        }
        i++;
    }
}
static void arrange(Monitor *m) {
    if (m->layout == 0) tile(m);
}
static void arrangemons(void) {
    for (int i = 0; i < nmons; i++) arrange(&mons[i]);
}
static void showhide(Monitor *m) {
    for (Client *c = m->clients; c; c = c->next) {
        if (isvisible(c, m)) {
            XMoveWindow(dpy, c->win, c->x, c->y);
            if ((m->layout == 1 || c->isfloating) && !c->isfullscreen)
                resizeclient(c, c->x, c->y, c->w, c->h);
            sendconfigure(c);
        } else {
            XMoveWindow(dpy, c->win, -10000, -10000);
        }
    }
}
static void showhideall(void) {
    for (int i = 0; i < nmons; i++) showhide(&mons[i]);
}
static int wintomon(Window w) {
    int x, y, di;
    unsigned int du;
    Window dw;
    if (XQueryPointer(dpy, root, &dw, &dw, &x, &y, &di, &di, &du)) {
        for (int i = 0; i < nmons; i++)
            if (x >= mons[i].wx && x < mons[i].wx + mons[i].ww && y >= mons[i].wy && y < mons[i].wy + mons[i].wh)
                return i;
    }
    (void)w;
    return selmon;
}
static void applystruts(void) {
    unsigned int i, num; Window d1, d2, *wins = NULL;
    int left = 0, right = 0, top = 0, bottom = 0;
    if (!XQueryTree(dpy, root, &d1, &d2, &wins, &num)) return;
    for (i = 0; i < num; i++) {
        Atom da; int di; unsigned long n, dl; unsigned char *pr = NULL; long *s;
        if (XGetWindowProperty(dpy, wins[i], netatom[NetWMStrutPartial], 0, 12, False, XA_CARDINAL, &da, &di, &n, &dl, &pr) == Success && pr && n >= 4) {
            s = (long*)pr; if (s[0]>left) left=s[0]; if (s[1]>right) right=s[1]; if (s[2]>top) top=s[2]; if (s[3]>bottom) bottom=s[3]; XFree(pr);
        } else {
            if (pr) XFree(pr);
            pr = NULL;
            if (XGetWindowProperty(dpy, wins[i], netatom[NetWMStrut], 0, 4, False, XA_CARDINAL, &da, &di, &n, &dl, &pr) == Success && pr && n >= 4) {
                s = (long*)pr; if (s[0]>left) left=s[0]; if (s[1]>right) right=s[1]; if (s[2]>top) top=s[2]; if (s[3]>bottom) bottom=s[3];
            }
            if (pr) XFree(pr);
        }
    }
    if (wins) XFree(wins);
    for (int mi = 0; mi < nmons; mi++) {
        Monitor *m = &mons[mi];
        int l = left - m->x; int t = top - m->y; int r = (m->x + m->w) - (sw - right); int b = (m->y + m->h) - (sh - bottom);
        if (l < 0) l = 0;
        if (t < 0) t = 0;
        if (r < 0) r = 0;
        if (b < 0) b = 0;
        m->wx = m->x + l; m->wy = m->y + t; m->ww = m->w - l - r; m->wh = m->h - t - b;
        if (m->ww < 100) m->ww = 100;
        if (m->wh < 100) m->wh = 100;
    }
    {
        unsigned long wa[36]; int nset = nmons < 9 ? nmons : 9;
        for (int mi = 0; mi < nset; mi++) { wa[mi*4+0]=(unsigned long)mons[mi].wx; wa[mi*4+1]=(unsigned long)mons[mi].wy; wa[mi*4+2]=(unsigned long)mons[mi].ww; wa[mi*4+3]=(unsigned long)mons[mi].wh; }
        XChangeProperty(dpy, root, netatom[NetWorkarea], XA_CARDINAL, 32, PropModeReplace, (unsigned char*)wa, nset*4);
    }
}
static void updategeom(void) {
    XineramaScreenInfo *info = NULL;
    int n = 0;
    if (XineramaIsActive(dpy)) {
        info = XineramaQueryScreens(dpy, &n);
    }
    if (!info || n <= 0) {
        free(mons);
        nmons = 1;
        mons = ecalloc(1, sizeof(Monitor));
        mons[0].x = mons[0].wx = 0;
        mons[0].y = mons[0].wy = 0;
        mons[0].w = mons[0].ww = sw;
        mons[0].h = mons[0].wh = sh;
        mons[0].tag = 0;
        mons[0].mfact = mfact;
        mons[0].layout = 0;
        mons[0].clients = NULL;
        mons[0].sel = NULL;
        selmon = 0;
        if (info) XFree(info);
        applystruts();
        return;
    }

    int count = 0;
    for (int i = 0; i < n; i++) {
        if (info[i].width <= 0 || info[i].height <= 0) continue;
        int dup = 0;
        for (int j = 0; j < i; j++) {
            if (info[j].width <= 0 || info[j].height <= 0) continue;
            if (info[i].x_org == info[j].x_org && info[i].y_org == info[j].y_org &&
                info[i].width == info[j].width && info[i].height == info[j].height) { dup = 1; break; }
        }
        if (!dup) count++;
    }
    if (count <= 0) count = 1;
    Monitor *newmons = ecalloc((size_t)count, sizeof(Monitor));
    int idx = 0;
    for (int i = 0; i < n && idx < count; i++) {
        if (info[i].width <= 0 || info[i].height <= 0) continue;
        int dup = 0;
        for (int j = 0; j < i; j++) {
            if (info[j].width <= 0 || info[j].height <= 0) continue;
            if (info[i].x_org == info[j].x_org && info[i].y_org == info[j].y_org &&
                info[i].width == info[j].width && info[i].height == info[j].height) { dup = 1; break; }
        }
        if (dup) continue;
        newmons[idx].x = newmons[idx].wx = info[i].x_org;
        newmons[idx].y = newmons[idx].wy = info[i].y_org;
        newmons[idx].w = newmons[idx].ww = info[i].width;
        newmons[idx].h = newmons[idx].wh = info[i].height;
        newmons[idx].tag = (mons && idx < nmons) ? mons[idx].tag : 0;
        newmons[idx].mfact = (mons && idx < nmons) ? mons[idx].mfact : mfact;
        newmons[idx].layout = (mons && idx < nmons) ? mons[idx].layout : 0;
        newmons[idx].clients = (mons && idx < nmons) ? mons[idx].clients : NULL;
        newmons[idx].sel = (mons && idx < nmons) ? mons[idx].sel : NULL;
        idx++;
    }
    free(mons);
    mons = newmons;
    nmons = count;
    if (selmon >= nmons) selmon = nmons - 1;
    XFree(info);
    applystruts();
}
static void grabkeys(void) {
    unsigned int mods[] = { 0, LockMask, Mod2Mask, LockMask|Mod2Mask };
    KeyCode code;
    XUngrabKey(dpy, AnyKey, AnyModifier, root);
    for (size_t i = 0; i < sizeof(keys)/sizeof(keys[0]); i++) {
        code = XKeysymToKeycode(dpy, keys[i].keysym);
        if (!code) continue;
        for (int j = 0; j < 4; j++)
            XGrabKey(dpy, code, keys[i].mod | mods[j], root, True, GrabModeAsync, GrabModeAsync);
    }
}
static void grabbuttons(Client *c, int focused) {
    unsigned int mods[] = { 0, LockMask, Mod2Mask, LockMask|Mod2Mask };
    XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
    if (!focused) {
        XGrabButton(dpy, AnyButton, AnyModifier, c->win, False, ButtonPressMask, GrabModeSync, GrabModeSync, None, None);
        return;
    }
    for (int j = 0; j < 4; j++) {
        XGrabButton(dpy, Button1, MOD | mods[j], c->win, False, ButtonPressMask|ButtonReleaseMask|PointerMotionMask, GrabModeAsync, GrabModeAsync, None, None);
        XGrabButton(dpy, Button3, MOD | mods[j], c->win, False, ButtonPressMask|ButtonReleaseMask|PointerMotionMask, GrabModeAsync, GrabModeAsync, None, None);
    }
}
static void setfullscreen(Client *c, int fs) {
    unsigned long data[2];
    if (fs && !c->isfullscreen) {
        c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h;
        c->oldfloating = c->isfloating;
        c->isfullscreen = 1;
        c->isfloating = 1;
        XSetWindowBorderWidth(dpy, c->win, 0);
        Monitor *m = clientmon(c);
        XMoveResizeWindow(dpy, c->win, m->wx, m->wy, (unsigned int)m->ww, (unsigned int)m->wh);
        XRaiseWindow(dpy, c->win);
        data[0] = (unsigned long)netatom[NetWMStateFullscreen];
        data[1] = (unsigned long)None;
        XChangeProperty(dpy, root, netatom[NetWMState], XA_ATOM, 32, PropModeReplace, (unsigned char *)data, 1);
        XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32, PropModeReplace, (unsigned char *)data, 1);
    } else if (!fs && c->isfullscreen) {
        c->isfullscreen = 0;
        c->isfloating = c->oldfloating;
        XSetWindowBorderWidth(dpy, c->win, (unsigned int)borderpx);
        c->x = c->oldx; c->y = c->oldy; c->w = c->oldw; c->h = c->oldh;
        XMoveResizeWindow(dpy, c->win, c->x, c->y, (unsigned int)c->w, (unsigned int)c->h);
        XDeleteProperty(dpy, c->win, netatom[NetWMState]);
    }
    sendconfigure(c);
}
static int isfixed(Window w) {
    XSizeHints h; long m;
    if (XGetWMNormalHints(dpy, w, &h, &m))
        if ((h.flags & PMinSize) && (h.flags & PMaxSize) && h.min_width == h.max_width && h.min_height == h.max_height) return 1;
    return 0;
}
static int haswtype(Window w, Atom t) {
    Atom da, *a = NULL; int di, ok = 0; unsigned long n, dl; unsigned char *p = NULL;
    if (XGetWindowProperty(dpy, w, netatom[NetWMWindowType], 0, 16, False, XA_ATOM, &da, &di, &n, &dl, &p) == Success && p) {
        a = (Atom *)p;
        for (unsigned long i = 0; i < n; i++) if (a[i] == t) { ok = 1; break; }
        XFree(p);
    }
    return ok;
}
static void manage(Window w, XWindowAttributes *wa) {
    Client *c;
    Window trans = None;
    Monitor *m = &mons[selmon];
    if (haswtype(w, netatom[NetWMWindowTypeDock])) { XMapWindow(dpy, w); XSelectInput(dpy, w, PropertyChangeMask); applystruts(); arrangemons(); return; }
    c = ecalloc(1, sizeof(Client));
    c->win = w;
    c->x = wa->x; c->y = wa->y; c->w = wa->width; c->h = wa->height;
    c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h;
    c->bw = borderpx;
    c->mon = selmon;
    c->tags = 1 << m->tag;
    c->isfloating = 0;
    c->isfullscreen = 0;
    c->oldfloating = 0;
    c->ignore_unmap = 0;
    c->cfact = 1.0f;
    updatetitle(c);
    if (c->w < 10) c->w = 400;
    if (c->h < 10) c->h = 300;
    XSetWindowBorderWidth(dpy, w, (unsigned int)borderpx);
    XSetWindowBorder(dpy, w, normcol);
    XSelectInput(dpy, w, EnterWindowMask|FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
    grabbuttons(c, 0);
    if (XGetTransientForHint(dpy, w, &trans) && trans) c->isfloating = 1;
    if (haswtype(w, netatom[NetWMWindowTypeDialog]) || isfixed(w)) c->isfloating = 1;
    attachglobal(c);
    attach(c);
    setclientstate(c, NormalState);
    XMapWindow(dpy, w);
    if (c->isfloating) {
        c->x = m->wx + (m->ww - c->w) / 2;
        c->y = m->wy + (m->wh - c->h) / 2;
        if (c->x < m->wx) c->x = m->wx;
        if (c->y < m->wy) c->y = m->wy;
        if (c->x + c->w > m->wx + m->ww) c->x = m->wx + m->ww - c->w;
        if (c->y + c->h > m->wy + m->wh) c->y = m->wy + m->wh - c->h;
        if (c->x < m->wx) c->x = m->wx;
        if (c->y < m->wy) c->y = m->wy;
        XMoveResizeWindow(dpy, w, c->x, c->y, (unsigned int)c->w, (unsigned int)c->h);
        XRaiseWindow(dpy, w);
    }
    updateclientlist();
    if (!scanning) { arrange(&mons[c->mon]); focus(c); }
}
static void unmanage(Client *c, int destroyed) {
    Monitor *m = clientmon(c);
    if (!destroyed) {
        c->ignore_unmap++;
        XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
        setclientstate(c, WithdrawnState);
        XSetWindowBorderWidth(dpy, c->win, 0);
        XSelectInput(dpy, c->win, NoEventMask);
    }
    detach(c);
    detachglobal(c);
    if (m->sel == c) m->sel = NULL;
    if (!destroyed) {

    }
    free(c);
    updateclientlist();
    arrange(m);
    focus(NULL);
}
static void onmaprequest(XEvent *e) {
    XWindowAttributes wa;
    XMapRequestEvent *ev = &e->xmaprequest;
    if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect)
        return;
    if (wintoclient(ev->window)) return;
    manage(ev->window, &wa);
}
static void onconfigurerequest(XEvent *e) {
    XConfigureRequestEvent *ev = &e->xconfigurerequest;
    Client *c = wintoclient(ev->window);
    if (c) {
        if (c->isfloating || mons[c->mon].layout == 1) {
            Monitor *m = clientmon(c);
            if (ev->value_mask & CWX) c->x = ev->x;
            if (ev->value_mask & CWY) c->y = ev->y;
            if (ev->value_mask & CWWidth) c->w = ev->width;
            if (ev->value_mask & CWHeight) c->h = ev->height;
            if (c->x + c->w < m->wx + 10) c->x = m->wx + 10 - c->w;
            if (c->y + c->h < m->wy + 10) c->y = m->wy + 10 - c->h;
            if (c->x > m->wx + m->ww - 10) c->x = m->wx + m->ww - 10;
            if (c->y > m->wy + m->wh - 10) c->y = m->wy + m->wh - 10;
            resizeclient(c, c->x, c->y, c->w, c->h);
        } else {
            sendconfigure(c);
        }
    } else {
        XWindowChanges wc;
        wc.x = ev->x; wc.y = ev->y; wc.width = ev->width; wc.height = ev->height;
        wc.border_width = ev->border_width; wc.sibling = ev->above; wc.stack_mode = ev->detail;
        XConfigureWindow(dpy, ev->window, (unsigned int)ev->value_mask, &wc);
    }
}
static void onconfigurenotify(XEvent *e) {
    XConfigureEvent *ev = &e->xconfigure;
    if (ev->window == root) {
        int oldsw = sw, oldsh = sh;
        sw = ev->width; sh = ev->height;
        if (oldsw != sw || oldsh != sh) {
            updategeom();
            for (int i = 0; i < nmons; i++) {
                for (Client *c = mons[i].clients; c; c = c->next) {
                    if (c->isfloating && !c->isfullscreen) {
                        if (c->x > mons[i].wx + mons[i].ww - 20) c->x = mons[i].wx + mons[i].ww - c->w - 20;
                        if (c->y > mons[i].wy + mons[i].wh - 20) c->y = mons[i].wy + mons[i].wh - c->h - 20;
                        if (c->x < mons[i].wx) c->x = mons[i].wx;
                        if (c->y < mons[i].wy) c->y = mons[i].wy;
                        resizeclient(c, c->x, c->y, c->w, c->h);
                    }
                }
            }
            arrangemons();
            showhideall();
        }
    }
}
static void onenternotify(XEvent *e) {
    XCrossingEvent *ev = &e->xcrossing;
    Client *c;
    int x, y, di; unsigned int du; Window dw;
    if ((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root) return;
    if (skip_enter && XQueryPointer(dpy, root, &dw, &dw, &x, &y, &di, &di, &du)) {
        if (x == saved_px && y == saved_py) return;
        skip_enter = 0;
    }
    c = wintoclient(ev->window);
    if (c) {
        if (selmon != c->mon) selmon = c->mon;
        focus(c);
    }
}
static void onpropertynotify(XEvent *e) {
    XPropertyEvent *ev = &e->xproperty;
    Client *c = wintoclient(ev->window);
    if (!c) {
        if (ev->atom == netatom[NetWMStrut] || ev->atom == netatom[NetWMStrutPartial]) { applystruts(); arrangemons(); }
        return;
    }
    if (ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName]) updatetitle(c);
    if (ev->atom == netatom[NetWMWindowType]) {
        if (haswtype(c->win, netatom[NetWMWindowTypeDialog]) && !c->isfloating) {
            Monitor *m = clientmon(c);
            c->isfloating = 1;
            c->x = m->wx + (m->ww - c->w) / 2;
            c->y = m->wy + (m->wh - c->h) / 2;
            resizeclient(c, c->x, c->y, c->w, c->h);
            arrange(m);
        }
    }
}
static void onunmapnotify(XEvent *e) {
    XUnmapEvent *ev = &e->xunmap;
    Client *c = wintoclient(ev->window);
    if (!c) { applystruts(); arrangemons(); return; }
    if (c->ignore_unmap > 0) { c->ignore_unmap--; return; }
    unmanage(c, 0);
}
static void ondestroynotify(XEvent *e) {
    XDestroyWindowEvent *ev = &e->xdestroywindow;
    Client *c = wintoclient(ev->window);
    if (c) unmanage(c, 1);
    else { applystruts(); arrangemons(); }
}
static void onclientmessage(XEvent *e) {
    XClientMessageEvent *cme = &e->xclient;
    Client *c = wintoclient(cme->window);
    if (!c) return;
    if (cme->message_type == netatom[NetWMState]) {
        Atom a = (Atom)cme->data.l[1];
        Atom b = (Atom)cme->data.l[2];
        if (a == netatom[NetWMStateFullscreen] || b == netatom[NetWMStateFullscreen]) {
            int action = cme->data.l[0];
            if (action == 1) setfullscreen(c, 1);
            else if (action == 0) setfullscreen(c, 0);
            else if (action == 2) setfullscreen(c, !c->isfullscreen);
            arrange(clientmon(c));
        }
    }
}
static void onfocusin(XEvent *e) {
    XFocusChangeEvent *ev = &e->xfocus;
    if (mons && mons[selmon].sel && ev->window != mons[selmon].sel->win)
        focus(mons[selmon].sel);
}
static void onkeypress(XEvent *e) {
    XKeyEvent *ev = &e->xkey;
    KeySym keysym = XLookupKeysym(ev, 0);
    unsigned int state = CLEANMASK(ev->state);
    for (size_t i = 0; i < sizeof(keys)/sizeof(keys[0]); i++) {
        if (keysym == keys[i].keysym && state == CLEANMASK(keys[i].mod)) {
            if (keys[i].func) keys[i].func(&keys[i].arg);
            return;
        }
    }
}
static void grabpointerfor(Window w, Cursor cur) {
    XGrabPointer(dpy, w, False, ButtonPressMask|ButtonReleaseMask|PointerMotionMask,
                 GrabModeAsync, GrabModeAsync, None, cur, CurrentTime);
}
static void onbuttonpress(XEvent *e) {
    XButtonEvent *ev = &e->xbutton;
    Client *c = wintoclient(ev->window);
    if (!c) return;
    Monitor *m = clientmon(c);
    if (selmon != c->mon) { selmon = c->mon; focus(c); }
    if (CLEANMASK(ev->state) == MOD && (ev->button == Button1 || ev->button == Button3)) {
        if (c->isfullscreen) return;
        if (!c->isfloating) {
            c->isfloating = 1;
            c->oldfloating = 1;
            arrange(m);
        }
        XRaiseWindow(dpy, c->win);
        int ox = c->x, oy = c->y, ow = c->w, oh = c->h;
        int sx = ev->x_root, sy = ev->y_root;
        Cursor cur = (ev->button == Button1) ? cur_move : cur_resize;
        grabpointerfor(root, cur);
        XEvent ev2;
        int done = 0;
        while (!done && !XNextEvent(dpy, &ev2)) {
            if (ev2.type == MotionNotify) {
                while (XCheckTypedEvent(dpy, MotionNotify, &ev2)) {}
                int nx = ox + (ev2.xmotion.x_root - sx);
                int ny = oy + (ev2.xmotion.y_root - sy);
                if (ev->button == Button1) {
                    if (nx < m->wx - c->w + 40) nx = m->wx - c->w + 40;
                    if (ny < m->wy) ny = m->wy;
                    if (nx > m->wx + m->ww - 40) nx = m->wx + m->ww - 40;
                    if (ny > m->wy + m->wh - 40) ny = m->wy + m->wh - 40;
                    resizeclient(c, nx, ny, c->w, c->h);
                } else {
                    int nw = MAX(60, ow + (ev2.xmotion.x_root - sx));
                    int nh = MAX(40, oh + (ev2.xmotion.y_root - sy));
                    int maxw = m->wx + m->ww - c->x;
                    int maxh = m->wy + m->wh - c->y;
                    if (nw > maxw) nw = maxw;
                    if (nh > maxh) nh = maxh;
                    if (nw < 60) nw = 60;
                    if (nh < 40) nh = 40;
                    resizeclient(c, c->x, c->y, nw, nh);
                }
            } else if (ev2.type == ButtonRelease) {
                done = 1;
            } else if (ev2.type == DestroyNotify) ondestroynotify(&ev2);
            else if (ev2.type == UnmapNotify) onunmapnotify(&ev2);
            else if (ev2.type == ConfigureNotify) onconfigurenotify(&ev2);
            else if (ev2.type == ClientMessage) onclientmessage(&ev2);
            else if (ev2.type == PropertyNotify) onpropertynotify(&ev2);
            else if (ev2.type == MapRequest) onmaprequest(&ev2);
        }
        XUngrabPointer(dpy, CurrentTime);
        XDefineCursor(dpy, root, cur_norm);
        {
            int nm = wintomon(c->win);
            if (nm != c->mon) {
                detach(c);
                c->mon = nm;
                c->tags = 1 << mons[nm].tag;
                attach(c);
                selmon = nm;
                arrangemons();
                focus(c);
            }
        }
    } else {
        focus(c);
        XAllowEvents(dpy, ReplayPointer, CurrentTime);
    }
}
static Client *dirclient(Monitor *m, Client *cur, int dir) {
    int cx = cur->x + cur->w/2;
    int cy = cur->y + cur->h/2;
    Client *best = NULL;
    long bestd = 0x7fffffff;
    for (Client *c = m->clients; c; c = c->next) {
        if (c == cur || !isvisible(c, m)) continue;
        int tx = c->x + c->w/2;
        int ty = c->y + c->h/2;
        int dx = tx - cx;
        int dy = ty - cy;
        int ok = 0;
        if (dir == 0) ok = dx < 0 && (abs(dx) >= abs(dy) / 2);
        if (dir == 1) ok = dx > 0 && (abs(dx) >= abs(dy) / 2);
        if (dir == 2) ok = dy < 0 && (abs(dy) >= abs(dx) / 2);
        if (dir == 3) ok = dy > 0 && (abs(dy) >= abs(dx) / 2);
        if (!ok) continue;
        {
            long dist;
            if (dir == 0 || dir == 1) dist = (long)abs(dx) + (long)abs(dy) * 2;
            else dist = (long)abs(dy) + (long)abs(dx) * 2;
            if (dist < bestd) { bestd = dist; best = c; }
        }
    }
    return best;
}
static void savepointer(void) {
    int x, y, di; unsigned int du; Window dw;
    if (XQueryPointer(dpy, root, &dw, &dw, &x, &y, &di, &di, &du)) { saved_px = x; saved_py = y; skip_enter = 1; }
}
static void focusdir(const Arg *a) {
    Monitor *m = &mons[selmon];
    Client *c = m->sel, *n;
    if (!c) { focus(NULL); return; }
    n = dirclient(m, c, a->i);
    if (n) { savepointer(); focus(n); restack(m); }
}
static void movewindir(const Arg *a) {
    Monitor *m = &mons[selmon];
    Client *c = m->sel, *n;
    int step = 32;
    if (!c || c->isfullscreen) return;
    if (c->isfloating) {
        int nx = c->x, ny = c->y;
        if (a->i == 0) nx -= step;
        if (a->i == 1) nx += step;
        if (a->i == 2) ny -= step;
        if (a->i == 3) ny += step;
        resizeclient(c, nx, ny, c->w, c->h);
       
        return;
    }
    n = dirclient(m, c, a->i);
    if (!n) return;
    /* swap positions in client list */
    {
        Client **pc = &m->clients, **pn = &m->clients;
        while (*pc && *pc != c) pc = &(*pc)->next;
        while (*pn && *pn != n) pn = &(*pn)->next;
        if (*pc && *pn && *pc != *pn) {
            if (c->next == n) {
                *pc = n; c->next = n->next; n->next = c;
            } else if (n->next == c) {
                *pn = c; n->next = c->next; c->next = n;
            } else {
                Client *tmp = c->next; c->next = n->next; n->next = tmp;
                tmp = *pc; *pc = *pn; *pn = tmp;
            }
        }
    }
    arrange(m);
    focus(c);
   
}
static void resizewin(const Arg *a) {
    Monitor *m = &mons[selmon];
    Client *c = m->sel;
    int step = 32;
    if (!c || c->isfullscreen) return;
    if (c->isfloating) {
        int nw = c->w, nh = c->h, nx = c->x, ny = c->y;
        if (a->i == 0) { nw -= step; }
        if (a->i == 1) { nw += step; }
        if (a->i == 2) { nh -= step; }
        if (a->i == 3) { nh += step; }
        if (nw < 80) nw = 80;
        if (nh < 50) nh = 50;
        if (nx + nw > m->wx + m->ww) nw = m->wx + m->ww - nx;
        if (ny + nh > m->wy + m->wh) nh = m->wy + m->wh - ny;
        resizeclient(c, nx, ny, nw, nh);
       
    } else {
        int idx = 0, cidx = -1;
        Client *t;
        for (t = m->clients; t; t = t->next) {
            if (!isvisible(t, m) || t->isfloating || t->isfullscreen) continue;
            if (t == c) cidx = idx;
            idx++;
        }
        if (a->i == 0) m->mfact = CLAMP(m->mfact - 0.02f, 0.1f, 0.9f);
        if (a->i == 1) m->mfact = CLAMP(m->mfact + 0.02f, 0.1f, 0.9f);
        if (cidx > 0) {
            int firststack = (cidx == 1);
            if (a->i == 2) c->cfact = CLAMP(c->cfact + (firststack ? -0.1f : 0.1f), 0.2f, 4.0f);
            if (a->i == 3) c->cfact = CLAMP(c->cfact + (firststack ? 0.1f : -0.1f), 0.2f, 4.0f);
        }
        arrange(m);
    }
}
static void togglefloating(const Arg *a) {
    (void)a;
    Client *c = mons[selmon].sel;
    Monitor *m = &mons[selmon];
    if (!c) return;
    if (c->isfullscreen) setfullscreen(c, 0);
    c->isfloating = !c->isfloating;
    c->oldfloating = c->isfloating;
    if (c->isfloating) {
        c->w = (m->ww * 2) / 3;
        c->h = (m->wh * 2) / 3;
        c->x = m->wx + (m->ww - c->w) / 2;
        c->y = m->wy + (m->wh - c->h) / 2;
        if (c->w < 200) c->w = 200;
        if (c->h < 150) c->h = 150;
        resizeclient(c, c->x, c->y, c->w, c->h);
        XRaiseWindow(dpy, c->win);
    }
    arrange(m);
}
static void spawncmd(const Arg *a) {
    pid_t pid;
    if (!a || !a->v) return;
    pid = fork();
    if (pid == 0) {
        if (dpy) close(ConnectionNumber(dpy));
        setsid();
        execvp(a->v[0], (char *const *)a->v);
        _exit(127);
    }
}
static void killclient(const Arg *a) {
    (void)a;
    Client *c = mons[selmon].sel;
    if (!c) return;
    if (hasatom(c->win, wmatom[WMDelete])) {
        XEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = ClientMessage;
        ev.xclient.window = c->win;
        ev.xclient.message_type = wmatom[WMProtocols];
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = (long)wmatom[WMDelete];
        ev.xclient.data.l[1] = (long)CurrentTime;
        XSendEvent(dpy, c->win, False, NoEventMask, &ev);
    } else {
        XKillClient(dpy, c->win);
    }
}
static void quitwm(const Arg *a) { (void)a; running = 0; }
static void togglefullscreen(const Arg *a) {
    (void)a;
    Client *c = mons[selmon].sel;
    if (!c) return;
    setfullscreen(c, !c->isfullscreen);
    arrange(clientmon(c));
}
static void focusmon(const Arg *a, int dir) {
    (void)a;
    if (nmons <= 1) return;
    int ni = selmon + dir;
    if (ni < 0) ni = nmons - 1;
    if (ni >= nmons) ni = 0;
    selmon = ni;
    focus(NULL);
}
static void focusmonnext(const Arg *a) { focusmon(a, +1); }
static void focusmonprev(const Arg *a) { focusmon(a, -1); }
static void tagmon(const Arg *a, int dir) {
    (void)a;
    Client *c = mons[selmon].sel;
    if (!c || nmons <= 1) return;
    int ni = selmon + dir;
    if (ni < 0) ni = nmons - 1;
    if (ni >= nmons) ni = 0;
    detach(c);
    c->mon = ni;
    c->tags = 1 << mons[ni].tag;
    attach(c);
    selmon = ni;
    arrange(&mons[dir > 0 ? (ni==0?nmons-1:ni-1) : (ni==nmons-1?0:ni+1)]);
    arrangemons();
    focus(c);
}
static void tagmonnext(const Arg *a) { tagmon(a, +1); }
static void tagmonprev(const Arg *a) { tagmon(a, -1); }
static void view(const Arg *a) {
    if (!a) return;
    unsigned int t = (unsigned int)a->i;
    if (t > 8) return;
    mons[selmon].tag = (int)t;
    showhideall();
    arrange(&mons[selmon]);
    focus(NULL);
    setcurrentdesktop();
}
static void tag(const Arg *a) {
    if (!a) return;
    Client *c = mons[selmon].sel;
    unsigned int t = (unsigned int)a->i;
    if (!c || t > 8) return;
    c->tags = 1 << t;
    showhideall();
    arrange(&mons[selmon]);
    focus(NULL);
}
static int xerror(Display *d, XErrorEvent *ee) {
    if (ee->error_code == BadWindow || ee->error_code == BadMatch ||
        ee->error_code == BadDrawable || ee->error_code == BadAccess) return 0;
    fprintf(stderr, "lswm: x error: request %d code %d\n", ee->request_code, ee->error_code);
    return xerrorxlib(d, ee);
}
static int xerrorstart(Display *d, XErrorEvent *ee) {
    (void)d; (void)ee;
    fprintf(stderr, "lswm: another window manager is already running\n");
    exit(1);
    return -1;
}
static void scan(void) {
    unsigned int i, num;
    Window d1, d2, *wins = NULL;
    XWindowAttributes wa;
    if (XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
        scanning = 1;
        for (i = 0; i < num; i++) {
            if (!XGetWindowAttributes(dpy, wins[i], &wa)) continue;
            if (wa.override_redirect || wa.map_state != IsViewable) continue;
            if (wintoclient(wins[i])) continue;
            manage(wins[i], &wa);
        }
        scanning = 0;
        if (wins) XFree(wins);
        arrangemons();
        focus(NULL);
    }
}
static void setup(void) {
    XSetWindowAttributes wa;
    screen = DefaultScreen(dpy);
    root = RootWindow(dpy, screen);
    sw = DisplayWidth(dpy, screen);
    sh = DisplayHeight(dpy, screen);
    normcol = getcolor(col_norm);
    selcol = getcolor(col_sel);
    bgcol = getcolor(col_bg);
    netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
    netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
    netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
    netatom[NetWMStateFullscreen] = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
    netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
    netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    netatom[NetWMWindowTypeDialog] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
    netatom[NetWMWindowTypeDock] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    netatom[NetClientList] = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
    netatom[NetCurrentDesktop] = XInternAtom(dpy, "_NET_CURRENT_DESKTOP", False);
    netatom[NetNumberOfDesktops] = XInternAtom(dpy, "_NET_NUMBER_OF_DESKTOPS", False);
    netatom[NetSupportingWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
    netatom[NetWMStrut] = XInternAtom(dpy, "_NET_WM_STRUT", False);
    netatom[NetWMStrutPartial] = XInternAtom(dpy, "_NET_WM_STRUT_PARTIAL", False);
    netatom[NetWorkarea] = XInternAtom(dpy, "_NET_WORKAREA", False);
    netatom[NetWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
    wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
    wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
    wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
    updategeom();
    cur_norm = XCreateFontCursor(dpy, XC_left_ptr);
    cur_move = XCreateFontCursor(dpy, XC_fleur);
    cur_resize = XCreateFontCursor(dpy, XC_sizing);
    wa.cursor = cur_norm;
    wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask|ButtonPressMask|PointerMotionMask|EnterWindowMask|LeaveWindowMask|StructureNotifyMask|PropertyChangeMask;
    XChangeWindowAttributes(dpy, root, CWEventMask|CWCursor, &wa);
    XSelectInput(dpy, root, wa.event_mask);
    XDefineCursor(dpy, root, cur_norm);
    XSetWindowBackground(dpy, root, bgcol);
    XClearWindow(dpy, root);
    wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
    {
        unsigned long data[1];
        data[0] = (unsigned long)wmcheckwin;
        XChangeProperty(dpy, wmcheckwin, netatom[NetSupportingWMCheck], XA_WINDOW, 32, PropModeReplace, (unsigned char *)data, 1);
        XChangeProperty(dpy, wmcheckwin, netatom[NetWMName], XInternAtom(dpy, "UTF8_STRING", False), 8, PropModeReplace, (unsigned char *)"lswm", 4);
        XChangeProperty(dpy, root, netatom[NetSupportingWMCheck], XA_WINDOW, 32, PropModeReplace, (unsigned char *)data, 1);
    }
    {
        unsigned char name[] = "lswm";
        XChangeProperty(dpy, root, netatom[NetWMName], XInternAtom(dpy, "UTF8_STRING", False), 8, PropModeReplace, name, 4);
    }
    {
        Atom supp[] = { netatom[NetSupported], netatom[NetWMName], netatom[NetWMState], netatom[NetWMStateFullscreen],
                        netatom[NetActiveWindow], netatom[NetWMWindowType], netatom[NetWMWindowTypeDialog], netatom[NetWMWindowTypeDock],
                        netatom[NetClientList], netatom[NetCurrentDesktop], netatom[NetNumberOfDesktops],
                        netatom[NetSupportingWMCheck], netatom[NetWMStrut], netatom[NetWMStrutPartial], netatom[NetWorkarea] };
        XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32, PropModeReplace, (unsigned char *)supp, 14);
    }
    setdesktopnames();
    setcurrentdesktop();
    clearactivewindow();
    grabkeys();
    XFlush(dpy);
}
static void cleanup(void) {
    Client *c, *n;
    for (c = clients_all; c; c = n) { n = c->snext;  free(c); }
    free(mons);
    XUngrabKey(dpy, AnyKey, AnyModifier, root);
    XFreeCursor(dpy, cur_norm);
    XFreeCursor(dpy, cur_move);
    XFreeCursor(dpy, cur_resize);
    XDestroyWindow(dpy, wmcheckwin);
    XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
    XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
    XCloseDisplay(dpy);
}
static void run(void) {
    XEvent ev;
    while (running && !XNextEvent(dpy, &ev)) {
        switch (ev.type) {
        case MapRequest: onmaprequest(&ev); break;
        case ConfigureRequest: onconfigurerequest(&ev); break;
        case ConfigureNotify: onconfigurenotify(&ev); break;
        case EnterNotify: onenternotify(&ev); break;
        case PropertyNotify: onpropertynotify(&ev); break;
        case UnmapNotify: onunmapnotify(&ev); break;
        case DestroyNotify: ondestroynotify(&ev); break;
        case ClientMessage: onclientmessage(&ev); break;
        case KeyPress: onkeypress(&ev); break;
        case ButtonPress: onbuttonpress(&ev); break;
        case FocusIn: onfocusin(&ev); break;
        default: break;
        }
    }
}
int main(void) {
    install_sigchld();
    dpy = XOpenDisplay(NULL);
    if (!dpy) die("lswm: cannot open display");
    fcntl(ConnectionNumber(dpy), F_SETFD, FD_CLOEXEC);
    xerrorxlib = XSetErrorHandler(xerrorstart);
    XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
    XSync(dpy, False);
    XSetErrorHandler(xerror);
    setup();
    scan();
    run();
    cleanup();
    return 0;
}
