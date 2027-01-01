#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/Xft/Xft.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { NetSupported,NetWMName,NetWMState,NetWMStateFs,NetActiveWindow,NetWMWindowType,NetWMWindowTypeDialog,NetClientList,NetCloseWindow,NetLast };
enum { WmProtocols,WmDelete,WmState,WmTakeFocus,WmLast };
typedef struct { Atom net[NetLast], wm[WmLast], utf8; } Atoms;
#define LEN(x) (sizeof(x)/sizeof((x)[0]))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,lo,hi) MIN(MAX((v),(lo)),(hi))
#define CLEAN(m) ((m) & ~(LockMask|Mod2Mask))
#define TAGS 9
#define CLOSE_MS 2000

typedef union { int i; const char **v; } Arg;
typedef struct Client Client;
struct Client { int x,y,w,h,oldx,oldy,oldw,oldh,bw,tag,vw,order,hidden,floating,fullscreen,oldfloating,ignore_unmap; long close_deadline; Window win; char name[128]; Client *next; };
typedef struct { int x,y,w,h,wx,wy,ww,wh,tag,barmapped,tagx[TAGS],tagw[TAGS],modex,modew; float mfacts[TAGS]; int layouts[TAGS],mleft; Client *clients,*sel,*tagsel[TAGS]; Window barwin; Pixmap pix; GC gc; } Monitor;
typedef struct { unsigned int mod; KeySym keysym; void (*func)(const Arg *); Arg arg; } Key;

static void spawncmd(const Arg *);
static void killclient(const Arg *);
static void quitwm(const Arg *);
static void reloadwm(const Arg *);
static void focusdir(const Arg *);
static void focusnext(const Arg *);
static void movewindir(const Arg *);
static void resizewin(const Arg *);
static void togglefloating(const Arg *);
static void togglefullscreen(const Arg *);
static void togglebar(const Arg *);
static void togglelayout(const Arg *);
static void togglemaster(const Arg *);
static void view(const Arg *);
static void tag(const Arg *);
#include "config.h"

static Display *dpy;
static Window root;
static int screen, sw, sh, running = 1, reloading, dragging, showbarv, statusdirty = 1, skiphover, hoverx, hovery, ptrx, ptry, ptrvalid, barh;
static Atoms A;
static Atom netstate, nettags;
static unsigned long bnorm, bsel;
static Monitor mon;
static Cursor cur;
static XftFont *xfont;
static XftColor cbg, cfg, cselbg, cselfg, cstatus, caccent;
static char status[128];

static Window lockwin = None, savesel = None;
static void (*handlers[LASTEvent])(XEvent *);

static void die(const char *m) { fprintf(stderr, "lswm: %s\n", m); exit(1); }
static void *ecalloc(size_t n, size_t s) { void *p = calloc(n, s); if (!p) die("calloc failed"); return p; }
static long nowms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L; }
static int visible(Client *c) { return c->tag == mon.tag; }
static int isfocused(Client *c) { return mon.sel == c; }
static Client *wintoclient(Window w) { for (Client *c = mon.clients; c; c = c->next) if (c->win == w) return c; return NULL; }

static Atom atom(const char *name) { return XInternAtom(dpy, name, False); }
static int hasatom(Window w, Atom prop, Atom val) {
	Atom type; int fmt; unsigned long n, after; unsigned char *d = NULL; int found = 0;
	if (XGetWindowProperty(dpy, w, prop, 0, 64, False, XA_ATOM, &type, &fmt, &n, &after, &d) != Success || !d) return 0;
	if (fmt == 32) for (unsigned long i = 0; i < n; i++) if (((Atom *)d)[i] == val) { found = 1; break; }
	XFree(d); return found;
}
static void setatoms(Window w, Atom prop, Atom *v, int n) { if (n > 0) XChangeProperty(dpy, w, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)v, n); }
static void setwinprop(Window w, Atom prop, Window v) { XChangeProperty(dpy, w, prop, XA_WINDOW, 32, PropModeReplace, (unsigned char *)&v, 1); }
static void delprop(Window w, Atom prop) { XDeleteProperty(dpy, w, prop); }

static void sendproto(Window w, Atom proto) {
	XEvent ev; memset(&ev, 0, sizeof(ev)); ev.type = ClientMessage; ev.xclient.window = w;
	ev.xclient.message_type = A.wm[WmProtocols]; ev.xclient.format = 32; ev.xclient.data.l[0] = (long)proto; ev.xclient.data.l[1] = CurrentTime;
	XSendEvent(dpy, w, False, NoEventMask, &ev);
}
static void setwmstate(Window w, long st) { long d[2] = { st, None }; XChangeProperty(dpy, w, A.wm[WmState], A.wm[WmState], 32, PropModeReplace, (unsigned char *)d, 2); }
static void setnetfs(Window w, int on) {
	Atom st[2]; int n = 0;
	if (on) st[n++] = A.net[NetWMStateFs];
	if (n) setatoms(w, A.net[NetWMState], st, n); else delprop(w, A.net[NetWMState]);
}
static void setborder(Client *c, int focused) {
	int bw = c->fullscreen ? 0 : (int)borderpx;
	if (c->bw != bw) { c->bw = bw; XSetWindowBorderWidth(dpy, c->win, (unsigned int)bw); }
	if (bw > 0) XSetWindowBorder(dpy, c->win, focused ? bsel : bnorm);
}
static void sendconf(Client *c) {
	XConfigureEvent ce = {0}; ce.type = ConfigureNotify; ce.display = dpy; ce.event = c->win; ce.window = c->win;
	ce.x = c->x; ce.y = c->y; ce.width = c->w; ce.height = c->h; ce.border_width = c->bw; XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}
static void cututf8(char *s) {
	size_t len = strlen(s), i = len;
	while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;
	if (!i) return;
	unsigned char c = (unsigned char)s[i - 1];
	int need = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
	if (len - (i - 1) < (size_t)need) s[i - 1] = '\0';
}
static void updatetitle(Client *c) {
	XTextProperty tp; char **list = NULL; int n = 0; c->name[0] = '\0';
	if (XGetTextProperty(dpy, c->win, &tp, A.net[NetWMName]) && tp.value) {
		if (tp.encoding == A.utf8 || tp.encoding == XA_STRING) strncpy(c->name, (char *)tp.value, sizeof(c->name) - 1);
		else if (XmbTextPropertyToTextList(dpy, &tp, &list, &n) == Success && list && n > 0 && *list) { strncpy(c->name, list[0], sizeof(c->name) - 1); XFreeStringList(list); }
		XFree(tp.value);
	}
	if (!c->name[0] && XGetTextProperty(dpy, c->win, &tp, XA_WM_NAME) && tp.value) {
		if (tp.encoding == A.utf8 || tp.encoding == XA_STRING) strncpy(c->name, (char *)tp.value, sizeof(c->name) - 1);
		else if (XmbTextPropertyToTextList(dpy, &tp, &list, &n) == Success && list && n > 0 && *list) { strncpy(c->name, list[0], sizeof(c->name) - 1); XFreeStringList(list); }
		XFree(tp.value);
	}
	c->name[sizeof(c->name) - 1] = '\0'; cututf8(c->name); if (!c->name[0]) strcpy(c->name, "lswm");
}
static void refreshstatus(void) {
	XTextProperty tp; if (!statusdirty) return; statusdirty = 0; status[0] = '\0';
	if (XGetWMName(dpy, root, &tp) && tp.value) {
		if ((tp.encoding == XA_STRING || tp.encoding == A.utf8) && tp.nitems > 0) {
			size_t n = (size_t)tp.nitems; if (n > sizeof(status) - 1) n = sizeof(status) - 1;
			memcpy(status, tp.value, n); status[n] = '\0'; status[strcspn(status, "\r\n")] = '\0'; cututf8(status);
		}
		XFree(tp.value);
	}
}
static void updateclientlist(void) {
	Window wins[256]; int n = 0;
	for (Client *c = mon.clients; c && n < 256; c = c->next) wins[n++] = c->win;
	if (!n) delprop(root, A.net[NetClientList]); else XChangeProperty(dpy, root, A.net[NetClientList], XA_WINDOW, 32, PropModeReplace, (unsigned char *)wins, n);
}
static void saveclient(Client *c) {
	int ord=0; for(Client *p=mon.clients;p;p=p->next){ if(p==c) break; ord++; }
	long d[12]={c->tag,c->x,c->y,c->w,c->h,c->oldx,c->oldy,c->oldw,c->oldh,(c->floating?1:0)|(c->fullscreen?2:0)|(c->oldfloating?4:0),c->vw,ord};
	XChangeProperty(dpy,c->win,netstate,XA_CARDINAL,32,PropModeReplace,(unsigned char*)d,12);
}
static int loadclient(Client *c) {
	Atom t; int fmt; unsigned long n,left; unsigned char *p=NULL; long d[12];
	if (XGetWindowProperty(dpy,c->win,netstate,0,12,False,XA_CARDINAL,&t,&fmt,&n,&left,&p)!=Success||!p) return 0;
	if (fmt!=32||n<11) { XFree(p); return 0; }
	memset(d,0,sizeof(d)); memcpy(d,p,sizeof(long)*(n>12?12:n)); XFree(p);
	if(d[0]>=0&&d[0]<TAGS) c->tag=(int)d[0];
	c->x=(int)d[1]; c->y=(int)d[2]; c->w=(int)d[3]; c->h=(int)d[4]; c->oldx=(int)d[5]; c->oldy=(int)d[6]; c->oldw=(int)d[7]; c->oldh=(int)d[8];
	c->floating=(d[9]&1)!=0; c->fullscreen=(d[9]&2)!=0; c->oldfloating=(d[9]&4)!=0; c->vw=(d[10]>=40&&d[10]<=250)?(int)d[10]:100; c->order=(n>=12)?(int)d[11]:0; return 1;
}
static void savestate(void) {
	long d[3+TAGS*2]; d[0]=mon.tag; d[1]=showbarv|(mon.mleft<<1); d[2]=mon.sel?(long)mon.sel->win:0;
	for(int i=0;i<TAGS;i++){ d[3+i]=mon.layouts[i]; d[3+TAGS+i]=(long)(mon.mfacts[i]*100); }
	XChangeProperty(dpy,root,nettags,XA_CARDINAL,32,PropModeReplace,(unsigned char*)d,3+TAGS*2);
}
static void loadstate(void) {
	Atom t; int fmt; unsigned long n,left; unsigned char *p=NULL; long d[3+TAGS*2]; int old=0;
	if (XGetWindowProperty(dpy,root,nettags,0,3+TAGS*2,False,XA_CARDINAL,&t,&fmt,&n,&left,&p)!=Success||!p) return;
	if (fmt==32 && n>=2+TAGS*2) {
		long dn = (long)(n>3+TAGS*2?3+TAGS*2:n); memset(d,0,sizeof(d)); memcpy(d,p,sizeof(long)*(size_t)dn);
		old = (n < 3+TAGS*2);
		if(d[0]>=0&&d[0]<TAGS) mon.tag=(int)d[0];
		showbarv=d[1]&1; mon.mleft=(d[1]&2)?1:0;
		if(!old) savesel=(Window)d[2];
		{ int off=old?2:3; for(int i=0;i<TAGS && (unsigned long)(off+TAGS+i)<n;i++){ if(d[off+i]==0||d[off+i]==1) mon.layouts[i]=(int)d[off+i]; int mf=(int)d[off+TAGS+i]; if(mf>=10&&mf<=90) mon.mfacts[i]=mf/100.0f; } }
	}
	XFree(p);
}
static void attach(Client *c) { c->next = mon.clients; mon.clients = c; }
static void detach(Client *c) { Client **tc = &mon.clients; while (*tc && *tc != c) tc = &(*tc)->next; if (*tc) *tc = c->next; c->next = NULL; }
static void unsel(Client *c) { if (mon.sel == c) mon.sel = NULL; for (int i = 0; i < TAGS; i++) if (mon.tagsel[i] == c) mon.tagsel[i] = NULL; }
static void sortclients(void){
	Client *sorted=NULL,*c=mon.clients;
	while(c){ Client *n=c->next,**p=&sorted; while(*p && (*p)->order<=c->order) p=&(*p)->next; c->next=*p; *p=c; c=n; }
	mon.clients=sorted;
}
static void hideclient(Client *c) { if (c->hidden) return; c->hidden = 1; c->ignore_unmap++; XUnmapWindow(dpy, c->win); setwmstate(c->win, IconicState); }

static void sizehints(Client *c, int *w, int *h) {
	XSizeHints hnt; long m; int bw = 0, bh = 0, minw = 10, minh = 10, maxw = 0, maxh = 0, incw = 0, inch = 0;
	if (XGetWMNormalHints(dpy, c->win, &hnt, &m)) {
		if (hnt.flags & PBaseSize) { bw = hnt.base_width; bh = hnt.base_height; } else if (hnt.flags & PMinSize) { bw = hnt.min_width; bh = hnt.min_height; }
		if (hnt.flags & PMinSize) { minw = hnt.min_width; minh = hnt.min_height; } else if (hnt.flags & PBaseSize) { minw = hnt.base_width; minh = hnt.base_height; }
		if (hnt.flags & PMaxSize) { maxw = hnt.max_width; maxh = hnt.max_height; }
		if (hnt.flags & PResizeInc) { incw = hnt.width_inc; inch = hnt.height_inc; }
	}
	if (minw <= 0) minw = 10;
	if (minh <= 0) minh = 10;
	*w = CLAMP(*w, minw, maxw > 0 ? maxw : *w); *h = CLAMP(*h, minh, maxh > 0 ? maxh : *h);
	if (incw > 0 && *w > bw) *w = bw + ((*w - bw) / incw) * incw;
	if (inch > 0 && *h > bh) *h = bh + ((*h - bh) / inch) * inch;
	if (*w < 10) *w = 10;
	if (*h < 10) *h = 10;
}
static void resizeclient(Client *c, int x, int y, int w, int h) {
	int bw2 = 2 * (int)borderpx, bw;
	if (c->fullscreen) { x = mon.x; y = mon.y; w = mon.w; h = mon.h; }
	else if (c->floating) {
		int maxw = MAX(mon.ww - bw2, 1), maxh = MAX(mon.wh - bw2, 1);
		sizehints(c, &w, &h);
		if (w > maxw) w = maxw;
		if (h > maxh) h = maxh;
		if (w < 80 && maxw >= 80) w = 80;
		if (h < 50 && maxh >= 50) h = 50;
		x = CLAMP(x, mon.wx, MAX(mon.wx, mon.wx + mon.ww - bw2 - w));
		y = CLAMP(y, mon.wy, MAX(mon.wy, mon.wy + mon.wh - bw2 - h));
	} else { w = MAX(w, 1); h = MAX(h, 1); }
	bw = c->fullscreen ? 0 : (int)borderpx;
	if (c->bw != bw) { c->bw = bw; XSetWindowBorderWidth(dpy, c->win, (unsigned int)bw); }
	if (bw > 0) XSetWindowBorder(dpy, c->win, isfocused(c) ? bsel : bnorm);
	if (c->x == x && c->y == y && c->w == w && c->h == h) return;
	c->x = x; c->y = y; c->w = w; c->h = h; XMoveResizeWindow(dpy, c->win, x, y, (unsigned int)w, (unsigned int)h);
}
static void floatcenter(Client *c, int w, int h) {
	int bw2 = 2 * (int)borderpx, maxw = MAX(mon.ww - bw2, 1), maxh = MAX(mon.wh - bw2, 1);
	sizehints(c, &w, &h);
	if (w > maxw) w = maxw;
	if (h > maxh) h = maxh;
	if (w < 80 && maxw >= 80) w = 80;
	if (h < 50 && maxh >= 50) h = 50;
	resizeclient(c, CLAMP(mon.wx + (mon.ww - w - bw2) / 2, mon.wx, mon.wx + mon.ww - bw2 - w), CLAMP(mon.wy + (mon.wh - h - bw2) / 2, mon.wy, mon.wy + mon.wh - bw2 - h), w, h);
}
static void drawbar(void) {
	if (!xfont || !mon.barwin || !mon.pix) return;
	refreshstatus();
	XftDraw *dr = XftDrawCreate(dpy, mon.pix, DefaultVisual(dpy, screen), DefaultColormap(dpy, screen));
	if (!dr) return;
	int x = 0, base = (int)barpad + xfont->ascent, W = mon.w, H = barh;
	XftDrawRect(dr, &cbg, 0, 0, (unsigned int)W, (unsigned int)H);
	for (int i = 0; i < TAGS; i++) {
		int occ = 0; for (Client *c = mon.clients; c; c = c->next) if (c->tag == i) { occ = 1; break; }
		int gw = 0; XGlyphInfo e; XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)tagicons[i], (int)strlen(tagicons[i]), &e); gw = (int)e.xOff;
		int tw = MAX(gw + 2 * (int)barpad, H);
		mon.tagx[i] = x; mon.tagw[i] = tw;
		if (i == mon.tag) XftDrawRect(dr, &cselbg, x, 0, (unsigned int)tw, (unsigned int)H);
		else if (occ) { int oh = MIN(2, H); XftDrawRect(dr, &caccent, x, bartop ? 0 : H - oh, (unsigned int)tw, (unsigned int)oh); }
		XftDrawStringUtf8(dr, i == mon.tag ? &cselfg : &cfg, xfont, x + (tw - gw) / 2, base, (const XftChar8 *)tagicons[i], (int)strlen(tagicons[i]));
		x += tw;
	}
	{
		const char *mi = (mon.sel && mon.sel->floating) ? "[~]" : (mon.layouts[mon.tag] == 1 ? "[=]" : "[#]");
		XGlyphInfo e; XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)mi, (int)strlen(mi), &e); int mw = (int)e.xOff + 2 * (int)barpad;
		mon.modex = x; mon.modew = mw;
		XftDrawRect(dr, &cselbg, x, 0, (unsigned int)mw, (unsigned int)H);
		XftDrawStringUtf8(dr, &cselfg, xfont, x + (int)barpad, base, (const XftChar8 *)mi, (int)strlen(mi));
		x += mw;
	}
	{
		const char *st = status[0] ? status : "lswm"; XGlyphInfo e; XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)st, (int)strlen(st), &e);
		int swid = (int)e.xOff, avail = W - x - swid - 2 * (int)barpad;
		Client *c = (mon.sel && visible(mon.sel)) ? mon.sel : NULL;
		if (c && avail > 0) {
			char t[128]; strncpy(t, c->name, sizeof(t) - 1); t[sizeof(t) - 1] = '\0';
			for (;;) { XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)t, (int)strlen(t), &e); if ((int)e.xOff <= avail || !t[0]) break; int l = (int)strlen(t) - 1; while (l > 0 && ((unsigned char)t[l] & 0xC0) == 0x80) l--; t[l] = '\0'; }
			XftDrawStringUtf8(dr, &cstatus, xfont, x + (int)barpad, base, (const XftChar8 *)t, (int)strlen(t));
		}
		const char *sp = st; while (*sp) { XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)sp, (int)strlen(sp), &e); if ((int)e.xOff <= MAX(W - x - (int)barpad, 0)) break; sp++; while ((*sp & 0xC0) == 0x80) sp++; }
		XGlyphInfo e2; XftTextExtentsUtf8(dpy, xfont, (const XftChar8 *)sp, (int)strlen(sp), &e2);
		XftDrawStringUtf8(dr, &cstatus, xfont, W - (int)e2.xOff - (int)barpad, base, (const XftChar8 *)sp, (int)strlen(sp));
	}
	{ int bl = H > 0 ? 1 : 0; if (bl) XftDrawRect(dr, &caccent, 0, bartop ? H - bl : 0, (unsigned int)W, (unsigned int)bl); }
	XCopyArea(dpy, mon.pix, mon.barwin, mon.gc, 0, 0, (unsigned int)W, (unsigned int)H, 0, 0);
	XftDrawDestroy(dr);
}
static int hasfullscreen(void) { for (Client *c = mon.clients; c; c = c->next) if (c->fullscreen && visible(c)) return 1; return 0; }
static int islock(Window w) {
	XWindowAttributes a; if (w==None||w==mon.barwin||!XGetWindowAttributes(dpy,w,&a)) return 0;
	return a.override_redirect && a.map_state==IsViewable && a.width>=sw && a.height>=sh;
}
static void checklock(void) {
	Window rr,pr,*ch; unsigned int n; lockwin=None;
	if(!XQueryTree(dpy,root,&rr,&pr,&ch,&n)) return;
	for(unsigned int i=0;i<n;i++) if(islock(ch[i])) { lockwin=ch[i]; break; }
	if(ch) XFree(ch);
}
static int barvisible(void) { return showbarv && xfont && !hasfullscreen(); }
static void raisebar(void) { if (mon.barmapped && !lockwin) XRaiseWindow(dpy, mon.barwin); }
static void applybargeom(void) {
	mon.wx = mon.x; mon.wy = mon.y; mon.ww = mon.w; mon.wh = mon.h;
	if (barvisible()) { if (bartop) mon.wy += barh; mon.wh = MAX(mon.wh - barh, 100); }
}
static void drawbars(void) {
	if (!xfont || !mon.barwin) return;
	int want = barvisible();
	if (want != mon.barmapped) { mon.barmapped = want; if (want) XMapWindow(dpy, mon.barwin); else XUnmapWindow(dpy, mon.barwin); }
	if (want) { if (!lockwin) XRaiseWindow(dpy, mon.barwin); drawbar(); }
}
static void arrange(void) {
	unsigned int n = 0, i = 0; int oh = (int)gappoh, ih = (int)gappih, bw = (int)borderpx, mw, sy, avail, rem, sumw = 0;
	for (Client *c = mon.clients; c; c = c->next) { if (!visible(c) || c->floating || c->fullscreen) continue; if (n > 0) sumw += (c->vw >= 40 && c->vw <= 250) ? c->vw : 100; n++; }
	if (!n) return;
	if (mon.layouts[mon.tag] == 1) {
		int cw = mon.ww - 2 * oh - 2 * bw, ch = mon.wh - 2 * oh - 2 * bw;
		for (Client *c = mon.clients; c; c = c->next) if (visible(c) && !c->floating && !c->fullscreen) resizeclient(c, mon.wx + oh, mon.wy + oh, MAX(cw, 1), MAX(ch, 1));
		if (mon.sel && visible(mon.sel) && !mon.sel->floating && !mon.sel->fullscreen) XRaiseWindow(dpy, mon.sel->win);
		for (Client *r = mon.clients; r; r = r->next) if (visible(r) && (r->floating || r->fullscreen)) XRaiseWindow(dpy, r->win);
		raisebar();
		return;
	}
	mw = n > 1 ? (int)(mon.ww * mon.mfacts[mon.tag]) : mon.ww; sy = mon.wy + oh; avail = mon.wh - 2 * oh; rem = (int)n - 1;
	for (Client *c = mon.clients; c; c = c->next) {
		if (!visible(c) || c->floating || c->fullscreen) continue;
		if (i == 0) {
			int cw = ((n == 1 ? mon.ww - 2 * oh : mw - oh) - 2 * bw), ch = mon.wh - 2 * oh - 2 * bw, mx = mon.mleft || n == 1 ? mon.wx + oh : mon.wx + mon.ww - mw;
			resizeclient(c, mx, mon.wy + oh, MAX(cw, 1), MAX(ch, 1));
		} else {
			int vw = (c->vw >= 40 && c->vw <= 250) ? c->vw : 100, slot = (rem == 1 || sumw <= 0) ? avail : (avail - (rem - 1) * ih) * vw / sumw;
			int cw = mon.ww - mw - ih - oh - 2 * bw, sx = mon.mleft ? mon.wx + mw + ih : mon.wx + oh; if (slot < 1) slot = 1;
			resizeclient(c, sx, sy, MAX(cw, 1), MAX(slot - 2 * bw, 1));
			sy += slot + ih; avail -= slot + ih; rem--; sumw -= vw;
		}
		i++;
	}
	raisebar();
}
static void showhide(void) {
	Client *sel = mon.sel && visible(mon.sel) ? mon.sel : (mon.tagsel[mon.tag] && visible(mon.tagsel[mon.tag]) ? mon.tagsel[mon.tag] : NULL);
	for (Client *c = mon.clients; c; c = c->next) {
		if (!visible(c)) { hideclient(c); continue; }
		if (c->fullscreen) resizeclient(c, mon.x, mon.y, mon.w, mon.h); else if (c->floating) resizeclient(c, c->x, c->y, c->w, c->h);
		if (c->hidden) { c->hidden = 0; setborder(c, isfocused(c)); XMapWindow(dpy, c->win); setwmstate(c->win, NormalState); }
		if ((c->floating || c->fullscreen) && c != sel) XRaiseWindow(dpy, c->win);
	}
	if (sel && (sel->floating || sel->fullscreen)) XRaiseWindow(dpy, sel->win);
	raisebar();
}

static void focus(Client *c) {
	if (c && !visible(c)) c = NULL;
	if (!c && mon.tagsel[mon.tag] && visible(mon.tagsel[mon.tag])) c = mon.tagsel[mon.tag];
	if (!c && mon.sel && visible(mon.sel)) c = mon.sel;
	if (!c) for (c = mon.clients; c && !visible(c); c = c->next) {}
	if (mon.sel && mon.sel != c) setborder(mon.sel, 0);
	mon.sel = c;
	if (c) {
		mon.tagsel[c->tag] = c; setborder(c, 1);
		if (c->floating || c->fullscreen || mon.layouts[mon.tag] == 1) XRaiseWindow(dpy, c->win);
		XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
		setwinprop(root, A.net[NetActiveWindow], c->win);
		if (hasatom(c->win, A.wm[WmProtocols], A.wm[WmTakeFocus])) sendproto(c->win, A.wm[WmTakeFocus]);
	} else { XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime); delprop(root, A.net[NetActiveWindow]); }
	drawbars();
}
static void grabkeys(void) {
	unsigned int mods[] = { 0, LockMask, Mod2Mask, LockMask | Mod2Mask };
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	for (size_t i = 0; i < LEN(keys); i++) { KeyCode code = XKeysymToKeycode(dpy, keys[i].keysym); if (!code) continue; for (int j = 0; j < 4; j++) XGrabKey(dpy, code, keys[i].mod | mods[j], root, True, GrabModeAsync, GrabModeAsync); }
}
static void setfullscreen(Client *c, int fs) {
	if (fs == c->fullscreen) return;
	if (fs) { c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h; c->oldfloating = c->floating; c->fullscreen = 1; c->floating = 1; setnetfs(c->win, 1); resizeclient(c, mon.x, mon.y, mon.w, mon.h); }
	else { c->fullscreen = 0; c->floating = c->oldfloating; setnetfs(c->win, 0); if (c->floating) resizeclient(c, c->oldx, c->oldy, c->oldw, c->oldh); else setborder(c, isfocused(c)); }
	if (!visible(c)) hideclient(c); else { c->hidden = 0; if (c->fullscreen || c->floating) XRaiseWindow(dpy, c->win); }
	applybargeom();
	arrange();
	drawbars();
}
static void manage(Window w, XWindowAttributes *wa) {
	Client *c = ecalloc(1, sizeof(Client)); Window trans = None; int restored = 0;
	c->win = w; c->x = wa->x; c->y = wa->y; c->w = wa->width; c->h = wa->height; c->oldx = c->x; c->oldy = c->y; c->oldw = c->w; c->oldh = c->h; c->bw = -1; c->tag = mon.tag; c->vw = 100;
	updatetitle(c); if (c->w < 10) c->w = 400; if (c->h < 10) c->h = 300;
	XSelectInput(dpy, w, EnterWindowMask | FocusChangeMask | PropertyChangeMask | StructureNotifyMask);
	XGrabButton(dpy, AnyButton, AnyModifier, w, False, ButtonPressMask, GrabModeSync, GrabModeSync, None, None);
	restored = loadclient(c);
	if (!restored) {
		{ Client *p = NULL; if (XGetTransientForHint(dpy, w, &trans) && trans) p = wintoclient(trans); if (p) { c->floating = 1; c->tag = p->tag; } }
		{ XSizeHints fh; long fm; if (XGetWMNormalHints(dpy, w, &fh, &fm) && (fh.flags & PMinSize) && (fh.flags & PMaxSize) && fh.min_width == fh.max_width && fh.min_height == fh.max_height) c->floating = 1; }
		if (hasatom(w, A.net[NetWMWindowType], A.net[NetWMWindowTypeDialog])) c->floating = 1;
		if (hasatom(w, A.net[NetWMState], A.net[NetWMStateFs])) { c->oldfloating = c->floating; c->fullscreen = 1; c->floating = 1; }
	} else if (c->fullscreen) c->floating = 1;
	attach(c); setwmstate(c->win, NormalState);
	if (c->fullscreen) { setnetfs(w, 1); resizeclient(c, mon.x, mon.y, mon.w, mon.h); }
	else if (c->floating) { if (restored) resizeclient(c, c->x, c->y, c->w, c->h); else floatcenter(c, c->w, c->h); }
	if (visible(c)) { c->hidden = 0; if (!c->fullscreen && !c->floating) arrange(); XMapWindow(dpy, w); if (c->floating || c->fullscreen) XRaiseWindow(dpy, w); }
	else { c->hidden = 1; if (wa->map_state == IsViewable) { c->ignore_unmap++; XUnmapWindow(dpy, c->win); } setwmstate(c->win, IconicState); }
	updateclientlist(); saveclient(c); if (visible(c)) focus(c); else drawbars();
}
static void unmanage(Client *c, int destroyed) {
	if (!destroyed) { c->ignore_unmap++; XUngrabButton(dpy, AnyButton, AnyModifier, c->win); setwmstate(c->win, WithdrawnState); XSetWindowBorderWidth(dpy, c->win, 0); XSelectInput(dpy, c->win, NoEventMask); }
	detach(c); unsel(c); free(c); updateclientlist(); arrange(); focus(NULL);
}
static void onmap(XEvent *e) { XWindowAttributes wa; XMapRequestEvent *ev = &e->xmaprequest; if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect) return; if (!wintoclient(ev->window)) manage(ev->window, &wa); }
static void onmapnotify(XEvent *e) {
	Window w = e->xmap.window;
	if (w == mon.barwin || wintoclient(w)) return;
	if (islock(w)) { lockwin = w; if (mon.barmapped) XLowerWindow(dpy, mon.barwin); }
}
static void onconfigreq(XEvent *e) {
	XConfigureRequestEvent *ev = &e->xconfigurerequest; Client *c = wintoclient(ev->window);
	if (c) {
		if (c->fullscreen) resizeclient(c, c->x, c->y, c->w, c->h);
		else if (c->floating) { int nx = c->x, ny = c->y, nw = c->w, nh = c->h; if (ev->value_mask & CWX) nx = ev->x; if (ev->value_mask & CWY) ny = ev->y; if (ev->value_mask & CWWidth) nw = ev->width; if (ev->value_mask & CWHeight) nh = ev->height; resizeclient(c, nx, ny, nw, nh); }
		else sendconf(c);
	} else { XWindowChanges wc; wc.x = ev->x; wc.y = ev->y; wc.width = ev->width; wc.height = ev->height; wc.border_width = ev->border_width; wc.sibling = ev->above; wc.stack_mode = ev->detail; XConfigureWindow(dpy, ev->window, (unsigned int)ev->value_mask, &wc); }
}
static void onconfignotify(XEvent *e) {
	XConfigureEvent *ev = &e->xconfigure;
	if (ev->window != root || (ev->width == sw && ev->height == sh)) return;
	sw = ev->width; sh = ev->height; mon.x = 0; mon.y = 0; mon.w = sw; mon.h = sh; applybargeom();
	if (mon.barwin) { int y = bartop ? mon.y : mon.y + mon.h - barh; XMoveResizeWindow(dpy, mon.barwin, mon.x, y, (unsigned int)mon.w, (unsigned int)barh); XFreePixmap(dpy, mon.pix); mon.pix = XCreatePixmap(dpy, mon.barwin, (unsigned int)mon.w, (unsigned int)barh, DefaultDepth(dpy, screen)); }
	arrange(); showhide(); drawbars();
}
static void onproperty(XEvent *e) {
	XPropertyEvent *ev = &e->xproperty; Client *c = wintoclient(ev->window);
	if (!c) { if (ev->window == root && ev->atom == XA_WM_NAME) { statusdirty = 1; drawbars(); } return; }
	if (ev->atom == XA_WM_NAME || ev->atom == A.net[NetWMName]) { updatetitle(c); drawbars(); }
	if (ev->atom == A.net[NetWMState]) { int fs = hasatom(c->win, A.net[NetWMState], A.net[NetWMStateFs]); if (fs != c->fullscreen) { setfullscreen(c, fs); arrange(); } }
}
static void onunmap(XEvent *e) {
	XUnmapEvent *ev = &e->xunmap; Client *c;
	if (ev->window == lockwin) { checklock(); drawbars(); return; }
	if (ev->event != root) return;
	c = wintoclient(ev->window); if (!c) return;
	if (c->ignore_unmap > 0) { c->ignore_unmap--; return; }
	unmanage(c, 0);
}
static void ondestroy(XEvent *e) {
	XDestroyWindowEvent *ev = &e->xdestroywindow;
	if (ev->window == lockwin) { checklock(); drawbars(); return; }
	if (ev->event != root) return;
	Client *c = wintoclient(ev->window); if (c) unmanage(c, 1);
}
static void killwin(Client *c) { if (!c) return; if (hasatom(c->win, A.wm[WmProtocols], A.wm[WmDelete])) { sendproto(c->win, A.wm[WmDelete]); c->close_deadline = nowms() + CLOSE_MS; } else XKillClient(dpy, c->win); }
static void onclientmsg(XEvent *e) {
	XClientMessageEvent *cm = &e->xclient; Client *c = wintoclient(cm->window);
	if (cm->message_type == A.net[NetCloseWindow]) { killwin(c); return; }
	if (!c) return;
	if (cm->message_type == A.net[NetActiveWindow]) { if (!visible(c)) { mon.tag = c->tag; arrange(); showhide(); } focus(c); if (mon.layouts[mon.tag] == 1) arrange(); return; }
	if (cm->message_type == A.net[NetWMState] && ((Atom)cm->data.l[1] == A.net[NetWMStateFs] || (Atom)cm->data.l[2] == A.net[NetWMStateFs])) {
		long a = cm->data.l[0]; if (a == 1) setfullscreen(c, 1); else if (a == 0) setfullscreen(c, 0); else setfullscreen(c, !c->fullscreen); arrange();
	}
}
static void onexpose(XEvent *e) { if (e->xexpose.window == mon.barwin && e->xexpose.count == 0) drawbar(); }
static void onfocusin(XEvent *e) { XFocusChangeEvent *ev = &e->xfocus; if (lockwin || ev->mode == NotifyGrab || ev->mode == NotifyUngrab) return; if (mon.sel && ev->window != mon.sel->win) focus(mon.sel); }
static void holdhover(void) { if (ptrvalid) { hoverx = ptrx; hovery = ptry; skiphover = 1; return; } Window d1, d2; int di; unsigned du; skiphover = XQueryPointer(dpy, root, &d1, &d2, &hoverx, &hovery, &di, &di, &du) ? 1 : 0; if (skiphover) { ptrx = hoverx; ptry = hovery; ptrvalid = 1; } }
static void onenter(XEvent *e) {
	XCrossingEvent *ev = &e->xcrossing; Client *c;
	if (!hoverfocus || dragging || lockwin || ev->mode != NotifyNormal || ev->detail == NotifyInferior) return;
	while (XCheckTypedEvent(dpy, EnterNotify, e)) ev = &e->xcrossing;
	ptrx = ev->x_root; ptry = ev->y_root; ptrvalid = 1;
	if (skiphover) { if (ptrx != hoverx || ptry != hovery) skiphover = 0; else return; }
	c = wintoclient(ev->window); if (!c || !visible(c) || mon.sel == c) return; focus(c);
}

static void onkeypress(XEvent *e) {
	KeySym ks = XLookupKeysym(&e->xkey, 0); unsigned int st = CLEAN(e->xkey.state);
	for (size_t i = 0; i < LEN(keys); i++) if (ks == keys[i].keysym && st == CLEAN(keys[i].mod) && keys[i].func) { keys[i].func(&keys[i].arg); return; }
}
static void onbutton(XEvent *e) {
	XButtonEvent *ev = &e->xbutton; ptrx = ev->x_root; ptry = ev->y_root; ptrvalid = 1;
	if (ev->window == mon.barwin) {
		if (CLEAN(ev->state) != 0 || ev->button != Button1) return;
		if (mon.modew && ev->x >= mon.modex && ev->x < mon.modex + mon.modew) { togglefloating(NULL); return; }
		for (int t = 0; t < TAGS; t++) if (mon.tagw[t] && ev->x >= mon.tagx[t] && ev->x < mon.tagx[t] + mon.tagw[t]) { Arg a = {.i = t}; view(&a); return; }
		return;
	}
	Client *c = wintoclient(ev->window); if (!c) return;
	focus(c); if (c->floating || c->fullscreen) XRaiseWindow(dpy, c->win);
	if (CLEAN(ev->state) != MOD || (ev->button != Button1 && ev->button != Button3) || c->fullscreen) { XAllowEvents(dpy, ReplayPointer, CurrentTime); return; }
	if (!c->floating) { c->floating = 1; arrange(); drawbars(); XRaiseWindow(dpy, c->win); }
	{ Window cw = c->win; int ox = c->x, oy = c->y, ow = c->w, oh = c->h, sx = ev->x_root, sy = ev->y_root, btn = ev->button, done = 0; XEvent ev2;
		if (XGrabPointer(dpy, root, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync, None, None, CurrentTime) != GrabSuccess) return;
		dragging = 1;
		while (!done && !XNextEvent(dpy, &ev2)) {
			if (ev2.type == MotionNotify) {
				while (XCheckTypedEvent(dpy, MotionNotify, &ev2)) {}
				ptrx = ev2.xmotion.x_root; ptry = ev2.xmotion.y_root; ptrvalid = 1;
				c = wintoclient(cw); if (!c) break;
				if (btn == Button1) resizeclient(c, ox + (ev2.xmotion.x_root - sx), oy + (ev2.xmotion.y_root - sy), c->w, c->h);
				else resizeclient(c, c->x, c->y, MAX(60, ow + (ev2.xmotion.x_root - sx)), MAX(40, oh + (ev2.xmotion.y_root - sy)));
				XFlush(dpy);
			} else if (ev2.type == ButtonRelease) { if ((int)ev2.xbutton.button == btn) done = 1; }
			else if (ev2.type == ButtonPress || ev2.type == KeyPress || ev2.type == KeyRelease) {}
			else if (handlers[ev2.type]) { handlers[ev2.type](&ev2); if (!wintoclient(cw)) break; }
		}
		dragging = 0; XUngrabPointer(dpy, CurrentTime);
		c = wintoclient(cw); if (c) saveclient(c);
	}
}
static void onmapping(XEvent *e) { XRefreshKeyboardMapping(&e->xmapping); grabkeys(); }

static Client *dirclient(Client *cur, int dir, int incfloat) {
	int cx = cur->x + cur->w / 2, cy = cur->y + cur->h / 2, horiz = dir < 2, pos = dir & 1; Client *best = NULL; long bestd = 0x7fffffffL;
	for (Client *c = mon.clients; c; c = c->next) {
		if (c == cur || !visible(c) || (!incfloat && c->floating)) continue;
		int dx = (c->x + c->w / 2) - cx, dy = (c->y + c->h / 2) - cy, prim = horiz ? dx : dy, perp = horiz ? dy : dx;
		if ((pos ? prim > 0 : prim < 0)) { long d = (long)abs(prim) * 4L + (long)abs(perp) * 2L; if (d < bestd) { bestd = d; best = c; } }
	}
	return best;
}
static void focusnext(const Arg *a) {
	Client *c = mon.sel, *n = NULL, *p; if (!c || !visible(c)) { focus(NULL); return; }
	if (a->i >= 0) { for (n = c->next; n; n = n->next) if (visible(n)) break; if (!n) for (n = mon.clients; n && n != c; n = n->next) if (visible(n)) break; }
	else { for (p = mon.clients; p && p != c; p = p->next) if (visible(p)) n = p; if (!n) for (p = mon.clients; p; p = p->next) if (p != c && visible(p)) n = p; }
	if (n) { holdhover(); focus(n); if (mon.layouts[mon.tag] == 1) arrange(); }
}
static void focusdir(const Arg *a) {
	Client *c=mon.sel,*n=NULL,*m=NULL; if(!c||!visible(c)){ focus(NULL); return; }
	if(mon.layouts[mon.tag]==0 && !c->floating && !c->fullscreen){
		for(m=mon.clients;m;m=m->next) if(visible(m)&&!m->floating&&!m->fullscreen) break;
		if(m){
			int tostack=(mon.mleft?a->i==1:a->i==0), tomaster=(mon.mleft?a->i==0:a->i==1);
			if(c==m && tostack){ for(n=m->next;n;n=n->next) if(visible(n)&&!n->floating&&!n->fullscreen) break; if(n){ holdhover(); focus(n); return; } }
			if(c!=m && tomaster){ holdhover(); focus(m); return; }
			if(c!=m && (a->i==2||a->i==3)){ Arg b={.i=a->i==3?1:-1}; focusnext(&b); return; }
		}
	}
	n=dirclient(c,a->i,1); if(!n){ Arg b={.i=(a->i==1||a->i==3)?1:-1}; focusnext(&b); return; }
	holdhover(); focus(n); if(mon.layouts[mon.tag]==1) arrange();
}
static void movewindir(const Arg *a) {
	Client *c = mon.sel, *n; if (!c || c->fullscreen) return;
	if (c->floating) { int nx = c->x, ny = c->y; if (a->i == 0) nx -= 32; if (a->i == 1) nx += 32; if (a->i == 2) ny -= 32; if (a->i == 3) ny += 32; holdhover(); resizeclient(c, nx, ny, c->w, c->h); saveclient(c); return; }
	n = dirclient(c, a->i, 0);
	if (!n) {
		Client *p = NULL, *nx = NULL, *q; for (q = mon.clients; q; q = q->next) { if (!visible(q) || q->floating || q->fullscreen) continue; if (q == c) break; p = q; }
		if (q == c) for (nx = c->next; nx; nx = nx->next) if (visible(nx) && !nx->floating && !nx->fullscreen) break;
		n = (a->i == 1 || a->i == 3) ? nx : p;
	}
	if (!n) return;
	{ Client **pc = &mon.clients, **pn = &mon.clients; while (*pc && *pc != c) pc = &(*pc)->next; while (*pn && *pn != n) pn = &(*pn)->next;
		if (*pc && *pn && *pc != *pn) { if (c->next == n) { *pc = n; c->next = n->next; n->next = c; } else if (n->next == c) { *pn = c; n->next = c->next; c->next = n; } else { Client *tmp = c->next; c->next = n->next; n->next = tmp; tmp = *pc; *pc = *pn; *pn = tmp; } } }
	updateclientlist(); holdhover(); arrange(); focus(c); saveclient(c);
}
static void resizewin(const Arg *a) {
	Client *c = mon.sel; if (!c || c->fullscreen) return;
	if (c->floating) { int nw = c->w, nh = c->h; if (a->i == 0) nw -= 32; if (a->i == 1) nw += 32; if (a->i == 2) nh -= 32; if (a->i == 3) nh += 32; resizeclient(c, c->x, c->y, MAX(nw, 80), MAX(nh, 50)); saveclient(c); return; }
	{ Client *pv = NULL, *nx = NULL, *q; int ismaster = 0, passed = 0, seen = 0;
		for (q = mon.clients; q; q = q->next) { if (!visible(q) || q->floating || q->fullscreen) continue; if (!seen) { seen = 1; if (q == c) { ismaster = 1; passed = 1; } continue; } if (q == c) { passed = 1; continue; } if (!passed) pv = q; else if (!nx) nx = q; }
		if (a->i == 2 || a->i == 3) { Client *o = NULL; int cd = 0, od = 0; if (ismaster) return; if (a->i == 2) { if (pv) { o = pv; cd = 10; od = -10; } else if (nx) { o = nx; cd = -10; od = 10; } } else { if (nx) { o = nx; cd = 10; od = -10; } else if (pv) { o = pv; cd = -10; od = 10; } } if (!o) return; c->vw = CLAMP(c->vw + cd, 40, 250); o->vw = CLAMP(o->vw + od, 40, 250); saveclient(c); saveclient(o); }
		else { mon.mfacts[mon.tag] = CLAMP(mon.mfacts[mon.tag] + (a->i == 1 ? 0.02f : -0.02f), 0.1f, 0.9f); savestate(); }
	}
	arrange();
}
static void togglefloating(const Arg *a) { (void)a; Client *c = mon.sel; if (!c) return; if (c->fullscreen) setfullscreen(c, 0); c->floating = !c->floating; if (c->floating) { floatcenter(c, MAX(mon.ww * 2 / 3, 200), MAX(mon.wh * 2 / 3, 150)); XRaiseWindow(dpy, c->win); } arrange(); drawbars(); saveclient(c); }
static void togglefullscreen(const Arg *a) { (void)a; if (mon.sel) { setfullscreen(mon.sel, !mon.sel->fullscreen); arrange(); saveclient(mon.sel); savestate(); } }
static void togglebar(const Arg *a) { (void)a; showbarv = !showbarv; applybargeom(); if (mon.barwin) { int y = bartop ? mon.y : mon.y + mon.h - barh; XMoveWindow(dpy, mon.barwin, mon.x, y); } arrange(); showhide(); drawbars(); savestate(); }
static void togglelayout(const Arg *a) { (void)a; mon.layouts[mon.tag] = !mon.layouts[mon.tag]; arrange(); focus(NULL); savestate(); }
static void togglemaster(const Arg *a) { (void)a; mon.mleft = !mon.mleft; arrange(); savestate(); }
static void view(const Arg *a) { if ((unsigned)a->i > 8 || a->i == mon.tag) { focus(NULL); return; } mon.tag = a->i; holdhover(); arrange(); showhide(); focus(NULL); savestate(); }
static void tag(const Arg *a) { Client *c = mon.sel; if (!c || (unsigned)a->i > 8 || c->tag == a->i) return; if (mon.tagsel[c->tag] == c) mon.tagsel[c->tag] = NULL; c->tag = a->i; holdhover(); arrange(); showhide(); focus(NULL); saveclient(c); }
static void spawncmd(const Arg *a) { if (!a || !a->v) return; if (fork() == 0) { if (dpy) close(ConnectionNumber(dpy)); setsid(); signal(SIGCHLD, SIG_DFL); execvp(a->v[0], (char *const *)a->v); perror(a->v[0]); _exit(127); } }
static void killclient(const Arg *a) { (void)a; killwin(mon.sel); }
static void quitwm(const Arg *a) { (void)a; running = 0; }
static void reloadwm(const Arg *a) { (void)a; reloading = 1; running = 0; }

static void setup(void) {
	XSetWindowAttributes wa;
	screen = DefaultScreen(dpy); root = RootWindow(dpy, screen); sw = DisplayWidth(dpy, screen); sh = DisplayHeight(dpy, screen);
	A.net[NetSupported] = atom("_NET_SUPPORTED"); A.net[NetWMName] = atom("_NET_WM_NAME"); A.net[NetWMState] = atom("_NET_WM_STATE");
	A.net[NetWMStateFs] = atom("_NET_WM_STATE_FULLSCREEN"); A.net[NetActiveWindow] = atom("_NET_ACTIVE_WINDOW"); A.net[NetWMWindowType] = atom("_NET_WM_WINDOW_TYPE");
	A.net[NetWMWindowTypeDialog] = atom("_NET_WM_WINDOW_TYPE_DIALOG"); A.net[NetClientList] = atom("_NET_CLIENT_LIST"); A.net[NetCloseWindow] = atom("_NET_CLOSE_WINDOW");
	A.wm[WmProtocols] = atom("WM_PROTOCOLS"); A.wm[WmDelete] = atom("WM_DELETE_WINDOW"); A.wm[WmState] = atom("WM_STATE"); A.wm[WmTakeFocus] = atom("WM_TAKE_FOCUS");
	A.utf8 = atom("UTF8_STRING");
	netstate = atom("_LSWM_STATE"); nettags = atom("_LSWM_TAGS");
	showbarv = bar;
	mon.x = 0; mon.y = 0; mon.w = sw; mon.h = sh; mon.tag = 0; mon.mleft = masterleft;
	for (int i = 0; i < TAGS; i++) { mon.layouts[i] = 0; mon.mfacts[i] = mfact; }
	loadstate();
	{ XColor c; Colormap cm = DefaultColormap(dpy, screen); if (XParseColor(dpy, cm, col_border_sel, &c) && XAllocColor(dpy, cm, &c)) bsel = c.pixel; else bsel = WhitePixel(dpy, screen); if (XParseColor(dpy, cm, col_border_norm, &c) && XAllocColor(dpy, cm, &c)) bnorm = c.pixel; else bnorm = BlackPixel(dpy, screen); }
	cur = XCreateFontCursor(dpy, XC_left_ptr); XDefineCursor(dpy, root, cur);
	if (bar) { xfont = font[0] ? XftFontOpenName(dpy, screen, font) : NULL; if (!xfont) xfont = XftFontOpenName(dpy, screen, "monospace"); if (!xfont) xfont = XftFontOpenName(dpy, screen, "fixed"); }
	if (xfont) {
		barh = xfont->ascent + xfont->descent + 2 * (int)barpad;
		Visual *vis = DefaultVisual(dpy, screen); Colormap cm = DefaultColormap(dpy, screen);
		XftColorAllocName(dpy, vis, cm, col_barbg, &cbg); XftColorAllocName(dpy, vis, cm, col_barfg, &cfg);
		XftColorAllocName(dpy, vis, cm, col_tag_sel_bg, &cselbg); XftColorAllocName(dpy, vis, cm, col_tag_sel_fg, &cselfg);
		XftColorAllocName(dpy, vis, cm, col_status, &cstatus); XftColorAllocName(dpy, vis, cm, col_accent, &caccent);
	}
	applybargeom();
	if (xfont) {
		XSetWindowAttributes ba = {0}; ba.override_redirect = True; ba.event_mask = ExposureMask | ButtonPressMask; ba.background_pixel = cbg.pixel;
		int y = bartop ? mon.y : mon.y + mon.h - barh;
		mon.barwin = XCreateWindow(dpy, root, mon.x, y, (unsigned int)mon.w, (unsigned int)barh, 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWEventMask | CWBackPixel, &ba);
		{ Atom dock = atom("_NET_WM_WINDOW_TYPE_DOCK"); XChangeProperty(dpy, mon.barwin, A.net[NetWMWindowType], XA_ATOM, 32, PropModeReplace, (unsigned char *)&dock, 1); }
		mon.pix = XCreatePixmap(dpy, mon.barwin, (unsigned int)mon.w, (unsigned int)barh, DefaultDepth(dpy, screen));
		mon.gc = XCreateGC(dpy, mon.barwin, 0, NULL);
		mon.barmapped = 0; drawbar();
	}
	wa.event_mask = SubstructureRedirectMask | SubstructureNotifyMask | StructureNotifyMask | PropertyChangeMask;
	XChangeWindowAttributes(dpy, root, CWEventMask, &wa);
	{ Atom sup[] = { A.net[NetSupported], A.net[NetWMName], A.net[NetWMState], A.net[NetWMStateFs], A.net[NetActiveWindow], A.net[NetWMWindowType], A.net[NetWMWindowTypeDialog], A.net[NetClientList], A.net[NetCloseWindow] }; setatoms(root, A.net[NetSupported], sup, (int)LEN(sup)); }
	grabkeys();
	handlers[MapRequest] = onmap; handlers[MapNotify] = onmapnotify; handlers[ConfigureRequest] = onconfigreq; handlers[ConfigureNotify] = onconfignotify; handlers[PropertyNotify] = onproperty;
	handlers[UnmapNotify] = onunmap; handlers[DestroyNotify] = ondestroy; handlers[ClientMessage] = onclientmsg; handlers[KeyPress] = onkeypress;
	handlers[ButtonPress] = onbutton; handlers[FocusIn] = onfocusin; handlers[EnterNotify] = onenter; handlers[Expose] = onexpose; handlers[MappingNotify] = onmapping;
	checklock();
	drawbars();
	XFlush(dpy);
}
static void scan(void) {
	unsigned int num; Window d1,d2,*wins=NULL; XWindowAttributes wa;
	if (!XQueryTree(dpy,root,&d1,&d2,&wins,&num)) return;
	for (unsigned int i=0;i<num;i++) {
		if (!XGetWindowAttributes(dpy,wins[i],&wa) || wa.override_redirect || wintoclient(wins[i])) continue;
		if (wa.map_state==IsViewable) manage(wins[i],&wa);
		else { Atom t; int fmt; unsigned long n,left; unsigned char *p=NULL; int has=XGetWindowProperty(dpy,wins[i],netstate,0,1,False,XA_CARDINAL,&t,&fmt,&n,&left,&p)==Success && p && n>0; if(p) XFree(p); if(has) manage(wins[i],&wa); }
	}
	if (wins) XFree(wins);
	sortclients();
	if (savesel) { Client *c=wintoclient(savesel); if(c){ mon.sel=c; mon.tagsel[c->tag]=c; } savesel=None; }
	applybargeom(); arrange(); showhide(); focus(mon.sel);
}
static void cleanup(void) {
	savestate();
	for (Client *c = mon.clients; c;) { Client *nx = c->next; saveclient(c); free(c); c = nx; }
	mon.clients = mon.sel = NULL; for (int i = 0; i < TAGS; i++) mon.tagsel[i] = NULL;
	XUngrabKey(dpy, AnyKey, AnyModifier, root); if (cur) XFreeCursor(dpy, cur);
	if (mon.pix) XFreePixmap(dpy, mon.pix);
	if (mon.gc) XFreeGC(dpy, mon.gc);
	if (mon.barwin) XDestroyWindow(dpy, mon.barwin);
	if (xfont) { Visual *vis = DefaultVisual(dpy, screen); Colormap cm = DefaultColormap(dpy, screen); XftColorFree(dpy, vis, cm, &cbg); XftColorFree(dpy, vis, cm, &cfg); XftColorFree(dpy, vis, cm, &cselbg); XftColorFree(dpy, vis, cm, &cselfg); XftColorFree(dpy, vis, cm, &cstatus); XftColorFree(dpy, vis, cm, &caccent); XftFontClose(dpy, xfont); xfont = NULL; }
	if (!reloading) delprop(root, A.net[NetActiveWindow]);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XSelectInput(dpy, root, NoEventMask); XSync(dpy, False); XCloseDisplay(dpy); dpy = NULL;
}
static int closetimeouts(void) {
	long now = nowms(), best = -1;
	for (Client *c = mon.clients; c; c = c->next) { long left; if (c->close_deadline <= 0) continue; if (now >= c->close_deadline) { XKillClient(dpy, c->win); c->close_deadline = 0; continue; } left = c->close_deadline - now; if (best < 0 || left < best) best = left; }
	return best < 0 ? -1 : (best > 60000 ? 60000 : (int)best);
}
static void run(void) {
	XEvent ev;
	while (running) {
		while (XPending(dpy)) { XNextEvent(dpy, &ev); if (ev.type >= 0 && ev.type < LASTEvent && handlers[ev.type]) handlers[ev.type](&ev); }
		XFlush(dpy); if (!running) break;
		struct pollfd pfd = { .fd = ConnectionNumber(dpy), .events = POLLIN };
		int n = poll(&pfd, 1, closetimeouts());
		if (n < 0) { if (errno == EINTR) continue; die("poll failed"); }
		if (n == 0) continue;
		if (pfd.revents & (POLLHUP | POLLERR)) break;
	}
}
static void onsig(int s) { (void)s; running = 0; }
static int xerr(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static int xerrstart(Display *d, XErrorEvent *e) { (void)d; (void)e; fprintf(stderr, "lswm: another window manager is already running\n"); exit(1); }
int main(int argc, char **argv) {
	struct sigaction sa; (void)argc;
	signal(SIGCHLD, SIG_IGN); memset(&sa, 0, sizeof(sa)); sa.sa_handler = onsig; sigemptyset(&sa.sa_mask); sigaction(SIGINT, &sa, NULL); sigaction(SIGTERM, &sa, NULL);
	dpy = XOpenDisplay(NULL); if (!dpy) { fprintf(stderr, "lswm: cannot open display\n"); return 1; }
	XSetErrorHandler(xerrstart); XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask); XSync(dpy, False); XSetErrorHandler(xerr);
	setup(); scan(); run(); cleanup();
	if (reloading) { char self[4096] = ""; ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1); const char *p = (n > 0) ? (self[n] = '\0', self) : argv[0]; execv(p, argv); execvp(argv[0], argv); fprintf(stderr, "lswm: cannot re-exec for reload\n"); return 1; }
	return 0;
}
