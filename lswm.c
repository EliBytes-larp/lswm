#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xinerama.h>
#include <X11/keysym.h>
#include <X11/Xft/Xft.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { NetSupported,NetWMName,NetWMState,NetWMStateFullscreen,NetActiveWindow,NetWMWindowType,NetWMWindowTypeDialog,
	NetWMWindowTypeDock,NetWMWindowTypeDesktop,NetClientList,NetCurrentDesktop,NetNumberOfDesktops,NetWMStrut,
	NetWMStrutPartial,NetWorkarea,NetSupportingWMCheck,NetLSWMState,NetLSWMTags,NetCloseWindow,NetLast };
enum { WmProtocols,WmDeleteWindow,WmState,WmTakeFocus,WmLast };
typedef struct { Atom net[NetLast], wm[WmLast], utf8; } Atoms;
typedef struct { int x,y,width,height; } ERect;
typedef struct { long l,r,t,b,ly1,ly2,ry1,ry2,tx1,tx2,bx1,bx2; } EStrut;
typedef struct { unsigned int width; unsigned long focused, unfocused; Colormap cmap; } Borders;
#define CLEANMASK(m) ((m) & ~(LockMask|Mod2Mask))
#define LENGTH(x) (sizeof(x)/sizeof((x)[0]))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,lo,hi) MIN(MAX((v),(lo)),(hi))
#define ABS(x) ((x)<0?-(x):(x))
#define CLOSE_TIMEOUT_MS 2000
#define WS 9

typedef union { int i; const char **v; } Arg;
typedef struct Client Client;
struct Client { int x,y,w,h,oldx,oldy,oldw,oldh,bw,tag,mon,vw,ord,ignore_unmap,hidden,isfloating,isfullscreen,oldfloating,argb,savedok; long close_deadline,saved[10]; Window win; char name[128]; Client *next; };
typedef struct { int x,y,w,h,wx,wy,ww,wh,tag,layout,barmapped,mleft,tagx[9],tagw[9],modex,modew; float mfact; Client *clients,*sel,*tagssel[9]; Window barwin; Pixmap pix; GC gc; } Monitor;
typedef struct { unsigned int mod; KeySym keysym; void (*func)(const Arg *); Arg arg; } Key;

static void spawncmd(const Arg *), killclient(const Arg *), quitwm(const Arg *), reloadwm(const Arg *);
static void focusdir(const Arg *), focusnext(const Arg *), movewindir(const Arg *), resizewin(const Arg *);
static void togglefloating(const Arg *), togglefullscreen(const Arg *), togglebar(const Arg *), togglelayout(const Arg *), togglemaster(const Arg *);
static void focusmon(const Arg *), tagmon(const Arg *), view(const Arg *), tag(const Arg *);
#include "config.h"

static Display *dpy; static Window root, wmcheckwin; static int screen, sw, sh, reloading, scanning, nmons, selmon;
static volatile sig_atomic_t running = 1;
static Atoms atoms; static Borders borders;
static Monitor *mons; static Cursor defcurs; static XftFont *xfont;
static int bar_h, showbar = 1, statusdirty = 1, usebar, skiphover, hoverx, hovery, ptrx, ptry, ptrvalid, dragging;
static char extstatus[128];
static XftColor barbg_c, barfg_c, selbg_c, selfg_c, status_c, occ_c;
static XftColor *barcols[] = { &barbg_c,&barfg_c,&selbg_c,&selfg_c,&status_c,&occ_c };
static void drawbars(void);
static void arrangemons(void);
static void showhideall(void);
static void applystruts(void);
static void updateclientlist(void);
static void arrange(Monitor *m);
static void resizeclient(Client *c,int x,int y,int w,int h);
static void floatcenter(Client *c,int w,int h);
static void saveclientstate(Client *c);
static void focus(Client *c);
static void grabkeys(void);
static void unselclient(Client *c);
static void attach(Client *c);
static void detach(Client *c);
static void hideclient(Client *c);
static Client *wintoclient(Window w);
static int readclientstate(Window w,long *d);
static void setfullscreen(Client *c,int fs);

static const char *const net_names[NetLast] = {
	[NetSupported]="_NET_SUPPORTED",[NetWMName]="_NET_WM_NAME",[NetWMState]="_NET_WM_STATE",[NetWMStateFullscreen]="_NET_WM_STATE_FULLSCREEN",
	[NetActiveWindow]="_NET_ACTIVE_WINDOW",[NetWMWindowType]="_NET_WM_WINDOW_TYPE",[NetWMWindowTypeDialog]="_NET_WM_WINDOW_TYPE_DIALOG",
	[NetWMWindowTypeDock]="_NET_WM_WINDOW_TYPE_DOCK",[NetWMWindowTypeDesktop]="_NET_WM_WINDOW_TYPE_DESKTOP",[NetClientList]="_NET_CLIENT_LIST",
	[NetCurrentDesktop]="_NET_CURRENT_DESKTOP",[NetNumberOfDesktops]="_NET_NUMBER_OF_DESKTOPS",[NetWMStrut]="_NET_WM_STRUT",
	[NetWMStrutPartial]="_NET_WM_STRUT_PARTIAL",[NetWorkarea]="_NET_WORKAREA",[NetSupportingWMCheck]="_NET_SUPPORTING_WM_CHECK",
	[NetLSWMState]="_LSWM_STATE",[NetLSWMTags]="_LSWM_TAGS",[NetCloseWindow]="_NET_CLOSE_WINDOW",
};
static const char *const wm_names[WmLast] = { [WmProtocols]="WM_PROTOCOLS",[WmDeleteWindow]="WM_DELETE_WINDOW",[WmState]="WM_STATE",[WmTakeFocus]="WM_TAKE_FOCUS" };

static void *ecalloc(size_t n, size_t s) { void *p=calloc(n,s); if(!p){ fprintf(stderr,"lswm: calloc failed\n"); exit(1);} return p; }
static long now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); return ts.tv_sec*1000L + ts.tv_nsec/1000000L; }
static int isfocused(const Client *c) { return c && c->mon==selmon && mons[c->mon].sel==c; }
static Monitor *cmon(Client *c) { return &mons[c->mon]; }
static int visible(Client *c, Monitor *m) { return c->mon==(int)(m-mons) && c->tag==m->tag; }
static void atoms_init(Atoms *a, Display *d) {
	for (int i=0;i<NetLast;i++) a->net[i]=XInternAtom(d, net_names[i], False);
	for (int i=0;i<WmLast;i++) a->wm[i]=XInternAtom(d, wm_names[i], False);
	a->utf8 = XInternAtom(d, "UTF8_STRING", False);
}
static int atoms_has(Display *d, Window w, Atom prop, Atom val) {
	Atom type; int fmt; unsigned long n, after; unsigned char *data=NULL; int found=0;
	if (XGetWindowProperty(d,w,prop,0,128,False,XA_ATOM,&type,&fmt,&n,&after,&data)!=Success || !data) return 0;
	if (fmt==32) for (unsigned long i=0;i<n;i++) if ((Atom)((long*)data)[i]==val) { found=1; break; }
	XFree(data); return found;
}
static int atoms_get(Display *d, Window w, Atom prop, Atom type, unsigned char **data, unsigned long *n, int *fmt) {
	Atom at; int af; unsigned long after; unsigned char *v=NULL; *data=NULL; *n=0; *fmt=0;
	if (XGetWindowProperty(d,w,prop,0,128,False,type,&at,&af,n,&after,&v)!=Success || !v) return 0;
	if (type!=AnyPropertyType && at!=type) { XFree(v); *n=0; return 0; }
	*data=v; *fmt=af; return 1;
}
static void atoms_set_atoms(Display *d, Window w, Atom prop, const Atom *v, int n) { if (n>0) XChangeProperty(d,w,prop,XA_ATOM,32,PropModeReplace,(unsigned char*)v,n); }
static void atoms_set_cardinal(Display *d, Window w, Atom prop, long v) { XChangeProperty(d,w,prop,XA_CARDINAL,32,PropModeReplace,(unsigned char*)&v,1); }
static void atoms_set_cardinals(Display *d, Window w, Atom prop, const long *v, int n) { if (n>0) XChangeProperty(d,w,prop,XA_CARDINAL,32,PropModeReplace,(const unsigned char*)v,n); }
static void atoms_set_window(Display *d, Window w, Atom prop, Window v) { long x=(long)v; XChangeProperty(d,w,prop,XA_WINDOW,32,PropModeReplace,(unsigned char*)&x,1); }
static void send_protocol(Display *d, Window w, Atom proto) {
	XEvent ev; memset(&ev,0,sizeof(ev)); ev.type=ClientMessage; ev.xclient.window=w; ev.xclient.message_type=atoms.wm[WmProtocols];
	ev.xclient.format=32; ev.xclient.data.l[0]=(long)proto; ev.xclient.data.l[1]=CurrentTime; XSendEvent(d,w,False,NoEventMask,&ev);
}
static void icccm_set_wm_state(Display *d, Window w, long state) { long data[2]={state,(long)None}; XChangeProperty(d,w,atoms.wm[WmState],atoms.wm[WmState],32,PropModeReplace,(unsigned char*)data,2); }
static void ewmh_set_fullscreen(Display *d, Window w, int on) {
	unsigned char *data=NULL; unsigned long n=0; int fmt=0; Atom st[32]; int cnt=0, present=0;
	if (atoms_get(d,w,atoms.net[NetWMState],XA_ATOM,&data,&n,&fmt) && fmt==32) { long *v=(long*)data; for (unsigned long i=0;i<n;i++) { if ((Atom)v[i]==atoms.net[NetWMStateFullscreen]) present=1; else if (cnt<31) st[cnt++]=(Atom)v[i]; } }
	if (data) XFree(data);
	if ((on && present) || (!on && !present)) return;
	if (on) st[cnt++]=atoms.net[NetWMStateFullscreen];
	if (cnt>0) atoms_set_atoms(d,w,atoms.net[NetWMState],st,cnt); else XDeleteProperty(d,w,atoms.net[NetWMState]);
}
static int ewmh_get_strut(Display *d, Window w, EStrut *s) {
	unsigned char *data=NULL; unsigned long n=0; int fmt=0, partial=0;
	for (int t=0;t<2;t++) { Atom p = atoms.net[t?NetWMStrut:NetWMStrutPartial]; unsigned long need=t?4:12; if (atoms_get(d,w,p,XA_CARDINAL,&data,&n,&fmt) && fmt==32 && n>=need) { partial=!t; break; } if (data){XFree(data); data=NULL;} }
	if (!data) return 0;
	memcpy(s,data,(partial?12:4)*sizeof(long)); XFree(data);
	if (!partial) { s->ly1=s->ry1=s->tx1=s->bx1=0; s->ly2=s->ry2=s->tx2=s->bx2=INT_MAX; }
	else { long *v=(long*)s; for (int i=4;i<12;i+=2) if (v[i+1] < v[i] || (v[i]==0&&v[i+1]==0)) { v[i]=0; v[i+1]=INT_MAX; } }
	return 1;
}
static void setborder(Client *c, int focused) {
	int w = c->isfullscreen ? 0 : (int)borders.width;
	if (c->bw != w) { c->bw=w; XSetWindowBorderWidth(dpy,c->win,(unsigned int)w); }
	if (w>0) { unsigned long px = (focused?borders.focused:borders.unfocused) | (c->argb?0xff000000UL:0); XSetWindowBorder(dpy,c->win,px); }
}
static void sendconfigure(Client *c) { XConfigureEvent ce={0}; ce.type=ConfigureNotify; ce.display=dpy; ce.event=c->win; ce.window=c->win; ce.x=c->x; ce.y=c->y; ce.width=c->w; ce.height=c->h; ce.border_width=c->bw; XSendEvent(dpy,c->win,False,StructureNotifyMask,(XEvent*)&ce); }
static void applysizehints(Client *c, int *w, int *h) {
	XSizeHints hint; long msize; int basew=0,baseh=0,minw=10,minh=10,maxw=0,maxh=0,incw=0,inch=0;
	if (XGetWMNormalHints(dpy,c->win,&hint,&msize)) {
		if (hint.flags&PBaseSize){ basew=hint.base_width; baseh=hint.base_height; } else if (hint.flags&PMinSize){ basew=hint.min_width; baseh=hint.min_height; }
		if (hint.flags&PMinSize){ minw=hint.min_width; minh=hint.min_height; } else if (hint.flags&PBaseSize){ minw=hint.base_width; minh=hint.base_height; }
		if (hint.flags&PMaxSize){ maxw=hint.max_width; maxh=hint.max_height; }
		if (hint.flags&PResizeInc){ incw=hint.width_inc; inch=hint.height_inc; }
	}
	if (minw<=0) minw=10;
	if (minh<=0) minh=10;
	*w = CLAMP(*w,minw,maxw>0?maxw:*w); *h = CLAMP(*h,minh,maxh>0?maxh:*h);
	if (incw>0 && *w>basew) *w = basew + ((*w-basew)/incw)*incw;
	if (inch>0 && *h>baseh) *h = baseh + ((*h-baseh)/inch)*inch;
	if (*w<10) *w=10;
	if (*h<10) *h=10;
}
static void cututf8(char *s) {
	size_t len=strlen(s), i=len;
	while(i>0 && ((unsigned char)s[i-1]&0xC0)==0x80) i--;
	if(!i) return;
	unsigned char c=(unsigned char)s[i-1];
	int need=c<0x80?1:(c&0xE0)==0xC0?2:(c&0xF0)==0xE0?3:(c&0xF8)==0xF0?4:1;
	if (len-(i-1) < (size_t)need) s[i-1]='\0';
}
static void updateclientlist(void) {
	int n=0; for (int i=0;i<nmons;i++) for (Client *c=mons[i].clients;c;c=c->next) n++;
	Window *wins = n? (Window*)malloc(sizeof(Window)*(size_t)n) : NULL; int k=0;
	for (int i=0;i<nmons;i++) for (Client *c=mons[i].clients;c;c=c->next) wins[k++]=c->win;
	if (!n) XDeleteProperty(dpy,root,atoms.net[NetClientList]); else XChangeProperty(dpy,root,atoms.net[NetClientList],XA_WINDOW,32,PropModeReplace,(const unsigned char*)wins,(int)n);
	free(wins);
}
static void saveclientstate(Client *c) {
	long d[10]; int ord=c->ord;
	if (!scanning) { ord=0; for (Client *q=mons[c->mon].clients;q && q!=c;q=q->next) ord++; c->ord=ord; }
	d[0]=c->mon; d[1]=c->tag; d[2]=c->isfullscreen?c->oldx:c->x; d[3]=c->isfullscreen?c->oldy:c->y; d[4]=c->isfullscreen?c->oldw:c->w; d[5]=c->isfullscreen?c->oldh:c->h;
	d[6]=c->isfullscreen?c->oldfloating:c->isfloating; d[7]=c->isfullscreen; d[8]=(c->vw>=40&&c->vw<=250)?c->vw:100; d[9]=ord;
	if (c->savedok && !memcmp(c->saved,d,sizeof(d))) return;
	memcpy(c->saved,d,sizeof(d)); c->savedok=1; atoms_set_cardinals(dpy,c->win,atoms.net[NetLSWMState],d,10);
}
static int readclientstate(Window w, long *d) {
	unsigned char *p=NULL; unsigned long n=0,sn; int fmt=0; memset(d,0,10*sizeof(long)); d[8]=100;
	if (!atoms_get(dpy,w,atoms.net[NetLSWMState],XA_CARDINAL,&p,&n,&fmt) || fmt!=32 || n<8) { if(p) XFree(p); return 0; }
	sn = n<10?n:10; memcpy(d,p,(size_t)sn*sizeof(long)); XFree(p); return 1;
}
static void savetags(void) {
	static long cache[51]; static int cachelen; long d[51]; int n;
	if (nmons<1 || nmons>16) return;
	n=3+3*nmons; d[0]=nmons; d[1]=selmon; d[2]=usebar?showbar:1;
	for (int i=0;i<nmons;i++) { float f=mons[i].mfact; uint32_t bits; d[3+i]=mons[i].tag; memcpy(&bits,&f,sizeof(bits)); d[3+nmons+i]=(long)bits; d[3+2*nmons+i]=mons[i].layout; }
	if (n==cachelen && !memcmp(d,cache,(size_t)n*sizeof(long))) return;
	memcpy(cache,d,(size_t)n*sizeof(long)); cachelen=n; atoms_set_cardinals(dpy,root,atoms.net[NetLSWMTags],d,n);
}
static void loadtags(void) {
	unsigned char *p=NULL; unsigned long n=0; int fmt=0,sn; long d[51];
	if (!mons||nmons<1 || !atoms_get(dpy,root,atoms.net[NetLSWMTags],XA_CARDINAL,&p,&n,&fmt) || fmt!=32 || n<3) { if(p) XFree(p); return; }
	sn=(int)n<51?(int)n:51; memcpy(d,p,(size_t)sn*sizeof(long)); XFree(p);
	if (d[0]<1 || d[0]>16 || sn < 3+2*(int)d[0]) return;
	selmon = CLAMP((int)d[1],0,nmons-1); showbar = usebar && d[2] ? 1 : 0;
	for (int i=0;i<(int)d[0] && i<nmons;i++) {
		float f; uint32_t bits=(uint32_t)d[3+(int)d[0]+i];
		if (d[3+i]>=0 && d[3+i]<=8) mons[i].tag=(int)d[3+i];
		memcpy(&f,&bits,sizeof(f)); if (f>=0.1f && f<=0.9f) mons[i].mfact=f;
		if (sn >= 3+3*(int)d[0] && (d[3+2*(int)d[0]+i]==0 || d[3+2*(int)d[0]+i]==1)) mons[i].layout=(int)d[3+2*(int)d[0]+i];
	}
}
static Client *wintoclient(Window w) { for (int i=0;i<nmons;i++) for (Client *c=mons[i].clients;c;c=c->next) if (c->win==w) return c; return NULL; }
static void hideclient(Client *c) { if (c->hidden) return; c->hidden=1; c->ignore_unmap++; XUnmapWindow(dpy,c->win); icccm_set_wm_state(dpy,c->win,IconicState); }
static void attach(Client *c) { Monitor *m=cmon(c); c->next=m->clients; m->clients=c; }
static void detach(Client *c) { Monitor *m=cmon(c); Client **tc=&m->clients; while(*tc && *tc!=c) tc=&(*tc)->next; if(*tc) *tc=c->next; c->next=NULL; }
static void unselclient(Client *c) { for (int i=0;i<nmons;i++){ if(mons[i].sel==c) mons[i].sel=NULL; for(int t=0;t<9;t++) if(mons[i].tagssel[t]==c) mons[i].tagssel[t]=NULL; } }
static void focus(Client *c) {
	Monitor *m=&mons[selmon];
	if (c && !visible(c,m)) c=NULL;
	if (!c && m->tagssel[m->tag] && visible(m->tagssel[m->tag],m)) c=m->tagssel[m->tag];
	if (!c && m->sel && visible(m->sel,m)) c=m->sel;
	if (!c) for (c=m->clients;c && !visible(c,m);c=c->next) {}
	if (m->sel && m->sel!=c) setborder(m->sel,0);
	m->sel=c;
	if (c) {
		m->tagssel[c->tag]=c; setborder(c,1);
		if (c->isfloating || c->isfullscreen || m->layout==1) XRaiseWindow(dpy,c->win);
		XSetInputFocus(dpy,c->win,RevertToPointerRoot,CurrentTime);
		atoms_set_window(dpy,root,atoms.net[NetActiveWindow],c->win);
		if (atoms_has(dpy,c->win,atoms.wm[WmProtocols],atoms.wm[WmTakeFocus])) send_protocol(dpy,c->win,atoms.wm[WmTakeFocus]);
	} else { XSetInputFocus(dpy,root,RevertToPointerRoot,CurrentTime); XDeleteProperty(dpy,root,atoms.net[NetActiveWindow]); }
	atoms_set_cardinal(dpy,root,atoms.net[NetCurrentDesktop],mons[selmon].tag);
	drawbars();
}
static void resizeclient(Client *c, int x, int y, int w, int h) {
	Monitor *m=cmon(c); int bw2=2*(int)borders.width, bw, bwchanged;
	if (c->isfullscreen) { x=m->x; y=m->y; w=m->w; h=m->h; }
	else if (c->isfloating) {
		int maxw=MAX(m->ww-bw2,1), maxh=MAX(m->wh-bw2,1);
		applysizehints(c,&w,&h);
		if (w>maxw) w=maxw;
		if (h>maxh) h=maxh;
		if (w<80 && maxw>=80) w=80;
		if (h<50 && maxh>=50) h=50;
		x = CLAMP(x,m->wx,MAX(m->wx,m->wx+m->ww-bw2-w));
		y = CLAMP(y,m->wy,MAX(m->wy,m->wy+m->wh-bw2-h));
	}
	else { w=MAX(w,1); h=MAX(h,1); }
	bw = c->isfullscreen ? 0 : (int)borders.width; bwchanged = c->bw!=bw;
	if (bwchanged) { c->bw=bw; XSetWindowBorderWidth(dpy,c->win,(unsigned int)bw); }
	if (bw>0) { unsigned long px = (isfocused(c)?borders.focused:borders.unfocused) | (c->argb?0xff000000UL:0); XSetWindowBorder(dpy,c->win,px); }
	if (!bwchanged && c->x==x && c->y==y && c->w==w && c->h==h) return;
	c->x=x; c->y=y; c->w=w; c->h=h; XMoveResizeWindow(dpy,c->win,x,y,(unsigned int)w,(unsigned int)h);
	if (!dragging) saveclientstate(c);
}
static void floatcenter(Client *c, int w, int h) {
	Monitor *m=cmon(c); int bw2=2*(int)borders.width, maxw=MAX(m->ww-bw2,1), maxh=MAX(m->wh-bw2,1);
	applysizehints(c,&w,&h); if (w>maxw) w=maxw; if (h>maxh) h=maxh; if (w<80 && maxw>=80) w=80; if (h<50 && maxh>=50) h=50;
	resizeclient(c, CLAMP(m->wx+(m->ww-w-bw2)/2,m->wx,m->wx+m->ww-bw2-w), CLAMP(m->wy+(m->wh-h-bw2)/2,m->wy,m->wy+m->wh-bw2-h), w, h);
}
static void arrange(Monitor *m) {
	unsigned int n=0,i=0; int oh=(int)gappoh, ih=(int)gappih, bw=(int)borders.width, mw, sy, avail, rem, sumw=0;
	for (Client *c=m->clients;c;c=c->next) { if (!visible(c,m)||c->isfloating||c->isfullscreen) continue; if (n>0) sumw += (c->vw>=40&&c->vw<=250)?c->vw:100; n++; }
	if (!n) return;
	if (m->layout==1) {
		int cw=m->ww-2*oh-2*bw, ch=m->wh-2*oh-2*bw;
		for (Client *c=m->clients;c;c=c->next) if (visible(c,m) && !c->isfloating && !c->isfullscreen) resizeclient(c,m->wx+oh,m->wy+oh,MAX(cw,1),MAX(ch,1));
		if (m->sel && visible(m->sel,m) && !m->sel->isfloating && !m->sel->isfullscreen) XRaiseWindow(dpy,m->sel->win);
		for (Client *r=m->clients;r;r=r->next) if (visible(r,m) && (r->isfloating||r->isfullscreen)) XRaiseWindow(dpy,r->win);
		return;
	}
	mw = n>1 ? (int)(m->ww*m->mfact) : m->ww; sy=m->wy+oh; avail=m->wh-2*oh; rem=(int)n-1;
	for (Client *c=m->clients;c;c=c->next) {
		if (!visible(c,m)||c->isfloating||c->isfullscreen) continue;
		if (i==0) {
			int cw=((n==1?m->ww-2*oh:mw-oh)-2*bw), ch=m->wh-2*oh-2*bw, mx=m->mleft||n==1?m->wx+oh:m->wx+m->ww-mw;
			resizeclient(c,mx,m->wy+oh,MAX(cw,1),MAX(ch,1));
		} else {
			int vw=(c->vw>=40&&c->vw<=250)?c->vw:100, slot=(rem==1||sumw<=0)?avail:(avail-(rem-1)*ih)*vw/sumw;
			int cw=m->ww-mw-ih-oh-2*bw, sx=m->mleft?m->wx+mw+ih:m->wx+oh; if (slot<1) slot=1;
			resizeclient(c,sx,sy,MAX(cw,1),MAX(slot-2*bw,1));
			sy += slot+ih; avail -= slot+ih; rem--; sumw -= vw;
		}
		i++;
	}
}
static void arrangemons(void) { for (int i=0;i<nmons;i++) arrange(&mons[i]); }
static void showhideall(void) {
	for (int i=0;i<nmons;i++) for (Client *c=mons[i].clients;c;c=c->next) if (!visible(c,&mons[i])) hideclient(c);
	for (int i=0;i<nmons;i++) { Monitor *m=&mons[i]; Client *sel=m->sel && visible(m->sel,m)?m->sel:(m->tagssel[m->tag] && visible(m->tagssel[m->tag],m)?m->tagssel[m->tag]:NULL);
		for (Client *c=m->clients;c;c=c->next) {
			if (!visible(c,m)) continue;
			if (c->isfullscreen) resizeclient(c,m->x,m->y,m->w,m->h);
			else if (c->isfloating) resizeclient(c,c->x,c->y,c->w,c->h);
			if (c->hidden) { c->hidden=0; setborder(c,isfocused(c)); XMapWindow(dpy,c->win); icccm_set_wm_state(dpy,c->win,NormalState); }
			if ((c->isfloating || c->isfullscreen) && c!=sel) XRaiseWindow(dpy,c->win);
		}
		if (sel && (sel->isfloating || sel->isfullscreen)) XRaiseWindow(dpy,sel->win);
	}
}
static void updatetitle(Client *c) {
	char **list=NULL; XTextProperty tp; int n=0; c->name[0]='\0';
	if (XGetTextProperty(dpy,c->win,&tp,atoms.net[NetWMName]) && tp.value) {
		if (tp.encoding==atoms.utf8 || tp.encoding==XA_STRING) strncpy(c->name,(char*)tp.value,sizeof(c->name)-1);
		else if (XmbTextPropertyToTextList(dpy,&tp,&list,&n)==Success && list && n>0 && *list){
			strncpy(c->name,list[0],sizeof(c->name)-1);
			XFreeStringList(list);
		}
		XFree(tp.value);
	}
	if (!c->name[0] && XGetTextProperty(dpy,c->win,&tp,XA_WM_NAME) && tp.value) {
		if (tp.encoding==atoms.utf8 || tp.encoding==XA_STRING) strncpy(c->name,(char*)tp.value,sizeof(c->name)-1);
		else if (XmbTextPropertyToTextList(dpy,&tp,&list,&n)==Success && list && n>0 && *list){
			strncpy(c->name,list[0],sizeof(c->name)-1);
			XFreeStringList(list);
		}
		XFree(tp.value);
	}
	c->name[sizeof(c->name)-1]='\0'; cututf8(c->name); if (!c->name[0]) strncpy(c->name,"lswm",sizeof(c->name)-1);
}
static void refreshstatus(void) {
	XTextProperty tp;
	if (!statusdirty) return;
	statusdirty=0; extstatus[0]='\0';
	if (XGetWMName(dpy,root,&tp) && tp.value) {
		if ((tp.encoding==XA_STRING || tp.encoding==atoms.utf8) && tp.nitems>0) {
			size_t n=(size_t)tp.nitems;
			if(n>sizeof(extstatus)-1) n=sizeof(extstatus)-1;
			memcpy(extstatus,tp.value,n);
			extstatus[n]='\0';
			extstatus[strcspn(extstatus,"\r\n")]='\0';
			cututf8(extstatus);
		}
		XFree(tp.value);
	}
}
static void allocxft(XftColor *c, const char *name) {
	memset(c,0,sizeof(*c));
	if (XftColorAllocName(dpy,DefaultVisual(dpy,screen),DefaultColormap(dpy,screen),name,c)) return;
	memset(c,0,sizeof(*c));
	XftColorAllocName(dpy,DefaultVisual(dpy,screen),DefaultColormap(dpy,screen),"#ffffff",c);
}
static int textw(const char *s) { XGlyphInfo e; XftTextExtentsUtf8(dpy,xfont,(const XftChar8*)s,(int)strlen(s),&e); return (int)e.xOff; }
static void drawbar(Monitor *m, const char *status) {
	int W=m->w,H=bar_h,x=0,base,occ=0; Client *c; XftDraw *dr;
	if (!xfont||!m->barwin||!m->pix||W<=0||H<=0) return;
	dr = XftDrawCreate(dpy,m->pix,DefaultVisual(dpy,screen),DefaultColormap(dpy,screen)); if (!dr) return;
	base=(int)barpad+xfont->ascent; m->modex=m->modew=0;
	XftDrawRect(dr,&barbg_c,0,0,(unsigned int)W,(unsigned int)H);
	for (c=m->clients;c;c=c->next) occ |= 1<<c->tag;
	for (int i=0;i<9;i++) {
		int gw=textw(tagicons[i]), tw=MAX(gw+2*(int)barpad,H), oh=H<2?H:2;
		m->tagx[i]=x;
		m->tagw[i]=tw;
		if (i==m->tag) XftDrawRect(dr,&selbg_c,x,0,(unsigned int)tw,(unsigned int)H);
		else if ((occ>>i & 1) && oh>0) XftDrawRect(dr,&occ_c,x,bartop?0:H-oh,(unsigned int)tw,(unsigned int)oh);
		XftDrawStringUtf8(dr,i==m->tag?&selfg_c:&barfg_c,xfont,x+(tw-gw)/2,base,(const XftChar8*)tagicons[i],(int)strlen(tagicons[i]));
		x+=tw;
	}
	c = (m->sel && m->sel->mon==(int)(m-mons) && visible(m->sel,m)) ? m->sel : NULL;
	{
		const char *mi=(c&&c->isfloating)?icon_float:(m->layout==1?icon_mono:icon_tile);
		int mw=textw(mi)+2*(int)barpad;
		m->modex=x;
		m->modew=mw;
		XftDrawRect(dr,&selbg_c,x,0,(unsigned int)mw,(unsigned int)H);
		XftDrawStringUtf8(dr,&selfg_c,xfont,x+(int)barpad,base,(const XftChar8*)mi,(int)strlen(mi));
		x+=mw;
	}
	{
		const char *st=status[0]?status:"lswm", *sp=st;
		int swid=textw(st), avail=W-x-swid-2*(int)barpad;
		if (c && avail>0) {
			char title[128];
			strncpy(title,c->name,sizeof(title)-1);
			title[sizeof(title)-1]='\0';
			while(title[0] && textw(title)>avail){
				int len=(int)strlen(title)-1;
				while(len>0 && ((unsigned char)title[len]&0xC0)==0x80) len--;
				title[len]='\0';
			}
			XftDrawStringUtf8(dr,&status_c,xfont,x+(int)barpad,base,(const XftChar8*)title,(int)strlen(title));
		}
		while(sp[0] && textw(sp) > MAX(W-x-(int)barpad,0)){
			sp++;
			while((*sp&0xC0)==0x80) sp++;
		}
		XftDrawStringUtf8(dr,&status_c,xfont,W-textw(sp)-(int)barpad,base,(const XftChar8*)sp,(int)strlen(sp));
	}
	{ int bl=MIN((int)barborder,H); if (bl>0) XftDrawRect(dr,&selbg_c,0,bartop?H-bl:0,(unsigned int)W,(unsigned int)bl); }
	XCopyArea(dpy,m->pix,m->barwin,m->gc,0,0,(unsigned int)W,(unsigned int)H,0,0);
	XftDrawDestroy(dr);
}
static int hasfullscreen(Monitor *m) { for (Client *c=m->clients;c;c=c->next) if (c->isfullscreen && visible(c,m)) return 1; return 0; }
static void drawbars(void) {
	if (!xfont) return;
	refreshstatus(); savetags();
	for (int i=0;i<nmons;i++) {
		Monitor *m=&mons[i];
		int want;
		if(!m->barwin) continue;
		want = usebar && showbar && !hasfullscreen(m);
		if (want!=m->barmapped){
			m->barmapped=want;
			if(want){
				XMapWindow(dpy,m->barwin);
				XLowerWindow(dpy,m->barwin);
			} else XUnmapWindow(dpy,m->barwin);
		}
		if(want) drawbar(m,extstatus);
	}
}
static void createbars(void) {
	if (!xfont || !usebar) return;
	refreshstatus();
	for (int i=0;i<nmons;i++) {
		Monitor *m = &mons[i];
		XSetWindowAttributes wa = {0};
		Atom dock = atoms.net[NetWMWindowType];
		int y = bartop ? m->y : m->y + m->h - bar_h;
		if (m->pix) XFreePixmap(dpy, m->pix);
		if (m->gc) XFreeGC(dpy, m->gc);
		if (m->barwin) XDestroyWindow(dpy, m->barwin);
		wa.override_redirect = True;
		wa.event_mask = ExposureMask | ButtonPressMask;
		wa.background_pixel = barbg_c.pixel;
		m->barwin = XCreateWindow(dpy, root, m->x, y, (unsigned int)m->w, (unsigned int)bar_h, 0,
			CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect|CWEventMask|CWBackPixel, &wa);
		XChangeProperty(dpy, m->barwin, atoms.net[NetWMWindowType], XA_ATOM, 32, PropModeReplace, (unsigned char *)&dock, 1);
		m->pix = XCreatePixmap(dpy, m->barwin, (unsigned int)m->w, (unsigned int)bar_h, DefaultDepth(dpy, screen));
		m->gc = XCreateGC(dpy, m->barwin, 0, NULL);
		m->barmapped = 0; m->modex = m->modew = 0;
		drawbar(m, extstatus);
		if (showbar && !hasfullscreen(m)) { m->barmapped = 1; XMapWindow(dpy, m->barwin); XLowerWindow(dpy, m->barwin); }
	}
}
static int span(long a, long b, int lo, int hi) { if (b < a) return 1; return a < (long)hi && b >= (long)lo; }
static void applystruts(void) {
	Window d1,d2,*wins=NULL; unsigned int num=0; ERect area; int ur,ub; int *m,*L,*R,*T,*B;
	if (nmons<1) return;
	m=ecalloc((size_t)nmons*4,sizeof(int)); L=m; R=L+nmons; T=R+nmons; B=T+nmons;
	for (int i=0;i<nmons;i++) { mons[i].wx=mons[i].x; mons[i].wy=mons[i].y; mons[i].ww=mons[i].w; mons[i].wh=mons[i].h; }
	if (XQueryTree(dpy,root,&d1,&d2,&wins,&num)) {
		for (unsigned int i=0;i<num;i++) { XWindowAttributes wa; EStrut s;
			if (!atoms_has(dpy,wins[i],atoms.net[NetWMWindowType],atoms.net[NetWMWindowTypeDock])) continue;
			if (!XGetWindowAttributes(dpy,wins[i],&wa) || wa.map_state!=IsViewable) continue;
			if (!ewmh_get_strut(dpy,wins[i],&s)) continue;
			for (int mi=0; mi<nmons; mi++) { Monitor *mo=&mons[mi];
				if (s.l>0 && mo->x==0 && span(s.ly1,s.ly2,mo->y,mo->y+mo->h)) L[mi]=MAX(L[mi],(int)MIN(MAX(s.l,0L),(long)mo->w));
				if (s.r>0 && mo->x+mo->w==sw && span(s.ry1,s.ry2,mo->y,mo->y+mo->h)) R[mi]=MAX(R[mi],(int)MIN(MAX(s.r,0L),(long)mo->w));
				if (s.t>0 && mo->y==0 && span(s.tx1,s.tx2,mo->x,mo->x+mo->w)) T[mi]=MAX(T[mi],(int)MIN(MAX(s.t,0L),(long)mo->h));
				if (s.b>0 && mo->y+mo->h==sh && span(s.bx1,s.bx2,mo->x,mo->x+mo->w)) B[mi]=MAX(B[mi],(int)MIN(MAX(s.b,0L),(long)mo->h));
			}
		}
		if (wins) XFree(wins);
	}
	for (int i=0;i<nmons;i++) { Monitor *mo=&mons[i]; mo->wx=mo->x+MAX(L[i],0); mo->wy=mo->y+MAX(T[i],0); mo->ww=MAX(mo->w-MAX(L[i],0)-MAX(R[i],0),100); mo->wh=MAX(mo->h-MAX(T[i],0)-MAX(B[i],0),100); }
	free(m);
	if (usebar && showbar) for (int i=0;i<nmons;i++) { if (bartop) mons[i].wy += bar_h; mons[i].wh = MAX(mons[i].wh-bar_h,100); }
	area.x=mons[0].wx; area.y=mons[0].wy; ur=mons[0].wx+mons[0].ww; ub=mons[0].wy+mons[0].wh;
	for (int i=1;i<nmons;i++) { area.x=MIN(area.x,mons[i].wx); area.y=MIN(area.y,mons[i].wy); ur=MAX(ur,mons[i].wx+mons[i].ww); ub=MAX(ub,mons[i].wy+mons[i].wh); }
	area.width=ur-area.x; area.height=ub-area.y;
	{ long v[WS*4]; for(int i=0;i<WS;i++){ v[i*4+0]=area.x; v[i*4+1]=area.y; v[i*4+2]=area.width; v[i*4+3]=area.height; } atoms_set_cardinals(dpy,root,atoms.net[NetWorkarea],v,WS*4); }
}
static void updategeom(void) {
	XineramaScreenInfo *info=NULL; int n=0,cnt=0,oldn=nmons,migrated=0; Monitor *old=mons,*nm; struct {int x,y,w,h;} *scr;
	if (XineramaIsActive(dpy)) info=XineramaQueryScreens(dpy,&n);
	scr = ecalloc((size_t)(n>0?n:1), sizeof(*scr));
	if (info) {
		for (int i=0;i<n;i++) { int x=info[i].x_org,y=info[i].y_org,w=info[i].width,h=info[i].height,dup=0; if(w<=0||h<=0) continue;
			if(x<0){w+=x;x=0;} if(y<0){h+=y;y=0;} if(x+w>sw) w=sw-x; if(y+h>sh) h=sh-y; if(w<=0||h<=0) continue;
			for (int j=0;j<cnt&&!dup;j++) if (scr[j].x==x && scr[j].y==y && scr[j].w==w && scr[j].h==h) { dup=1; break; }
			if (dup) continue;
			scr[cnt].x=x; scr[cnt].y=y; scr[cnt].w=w; scr[cnt].h=h; cnt++; }
		XFree(info);
	}
	if (cnt==0) { scr[0].x=0; scr[0].y=0; scr[0].w=sw; scr[0].h=sh; cnt=1; }
	nm = ecalloc((size_t)cnt,sizeof(Monitor));
	{
		int *used = ecalloc((size_t)(oldn>0?oldn:1), sizeof(int));
		for (int i=0;i<cnt;i++) { Monitor *mo=&nm[i], *o=NULL; int bj=-1; long ba=0, bd=0;
			for (int j=0; old && j<oldn; j++) { int ow=MIN(scr[i].x+scr[i].w,old[j].x+old[j].w)-MAX(scr[i].x,old[j].x), oh=MIN(scr[i].y+scr[i].h,old[j].y+old[j].h)-MAX(scr[i].y,old[j].y); long a=(ow>0&&oh>0)?(long)ow*oh:0; if(!used[j] && a>ba){ba=a; bj=j;} }
			if (bj<0) for (int j=0; old && j<oldn; j++) { long dx=(long)(old[j].x+old[j].w/2)-(scr[i].x+scr[i].w/2), dy=(long)(old[j].y+old[j].h/2)-(scr[i].y+scr[i].h/2), d=dx*dx+dy*dy; if(!used[j] && (bj<0||d<bd)){bd=d; bj=j;} }
			if (bj>=0) { used[bj]=1; o=&old[bj]; }
			mo->x=mo->wx=scr[i].x; mo->y=mo->wy=scr[i].y; mo->w=mo->ww=scr[i].w; mo->h=mo->wh=scr[i].h;
			mo->tag=o?o->tag:0; mo->layout=o?o->layout:0; mo->mfact=o?o->mfact:mfact; mo->mleft=o?o->mleft:masterleft;
			mo->clients=o?o->clients:NULL; mo->sel=o?o->sel:NULL; mo->barwin=o?o->barwin:None; mo->pix=o?o->pix:None; mo->gc=o?o->gc:None;
			if (o) memcpy(mo->tagssel,o->tagssel,sizeof(mo->tagssel));
		}
		for (int j=0; old && j<oldn; j++) { if (used[j]) continue;
			if (old[j].barwin) XDestroyWindow(dpy,old[j].barwin);
			if (old[j].pix) XFreePixmap(dpy,old[j].pix);
			if (old[j].gc) XFreeGC(dpy,old[j].gc);
			for (Client *c=old[j].clients;c;) { Client *nx=c->next; int dst=CLAMP(selmon,0,cnt-1); c->mon=dst; c->tag=nm[dst].tag; c->next=nm[dst].clients; nm[dst].clients=c; migrated=1; c=nx; }
		}
		free(used);
	}
	free(scr); free(old); mons=nm; nmons=cnt; selmon=CLAMP(selmon,0,cnt-1);
	if (migrated) for (int i=0;i<nmons;i++) for (Client *c=mons[i].clients;c;c=c->next) saveclientstate(c);
	{ static int done; if (!done) { loadtags(); done=1; } }
	applystruts(); createbars(); if (nmons>0) { atoms_set_cardinal(dpy,root,atoms.net[NetCurrentDesktop],mons[selmon].tag); updateclientlist(); }
}
static void grabkeys(void) {
	unsigned int mods[] = {0,LockMask,Mod2Mask,LockMask|Mod2Mask};
	XUngrabKey(dpy,AnyKey,AnyModifier,root);
	for (size_t i=0;i<LENGTH(keys);i++) { KeyCode code=XKeysymToKeycode(dpy,keys[i].keysym); if(!code) continue; for(int j=0;j<4;j++) XGrabKey(dpy,code,keys[i].mod|mods[j],root,True,GrabModeAsync,GrabModeAsync); }
}
static void setfullscreen(Client *c, int fs) {
	Monitor *m=cmon(c);
	if (fs == c->isfullscreen) return;
	if (fs) { c->oldx=c->x; c->oldy=c->y; c->oldw=c->w; c->oldh=c->h; c->oldfloating=c->isfloating; c->isfullscreen=1; c->isfloating=1; ewmh_set_fullscreen(dpy,c->win,1); resizeclient(c,m->x,m->y,m->w,m->h); }
	else { c->isfullscreen=0; c->isfloating=c->oldfloating; ewmh_set_fullscreen(dpy,c->win,0); if (c->isfloating) resizeclient(c,c->oldx,c->oldy,c->oldw,c->oldh); else setborder(c,isfocused(c)); }
	if (!visible(c,m)) hideclient(c); else { c->hidden=0; if (c->isfullscreen || c->isfloating) XRaiseWindow(dpy,c->win); }
	drawbars();
}
static void manage(Window w, XWindowAttributes *wa) {
	Monitor *m=&mons[selmon];
	if (atoms_has(dpy,w,atoms.net[NetWMWindowType],atoms.net[NetWMWindowTypeDock])) { XSelectInput(dpy,w,PropertyChangeMask|StructureNotifyMask); XMapWindow(dpy,w); applystruts(); arrangemons(); showhideall(); return; }
	if (atoms_has(dpy,w,atoms.net[NetWMWindowType],atoms.net[NetWMWindowTypeDesktop])) { XMapWindow(dpy,w); XLowerWindow(dpy,w); return; }
	Client *c=ecalloc(1,sizeof(Client)); Window trans=None; int restored=0;
	c->win=w; c->x=wa->x; c->y=wa->y; c->w=wa->width; c->h=wa->height; c->oldx=c->x; c->oldy=c->y; c->oldw=c->w; c->oldh=c->h; c->bw=-1; c->argb=wa->depth==32; c->vw=100; c->mon=selmon; c->tag=m->tag;
	{
		long d[10];
		if (readclientstate(c->win,d)) {
			restored=1;
			if(d[0]>=0&&d[0]<nmons) c->mon=(int)d[0];
			if(d[1]>=0&&d[1]<=8) c->tag=(int)d[1];
			c->x=c->oldx=(int)d[2];
			c->y=c->oldy=(int)d[3];
			if(d[4]>=10) c->w=c->oldw=(int)d[4];
			if(d[5]>=10) c->h=c->oldh=(int)d[5];
			c->isfloating=d[6]?1:0;
			c->isfullscreen=d[7]?1:0;
			if(d[8]>=40&&d[8]<=250) c->vw=(int)d[8];
			if(d[9]>=0&&d[9]<=4096) c->ord=(int)d[9];
			if(c->isfullscreen){
				c->oldfloating=c->isfloating;
				c->isfloating=1;
			}
		}
	}
	m=&mons[c->mon]; updatetitle(c); if(c->w<10) c->w=400; if(c->h<10) c->h=300;
	XSelectInput(dpy,w,EnterWindowMask|FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
	XGrabButton(dpy,AnyButton,AnyModifier,w,False,ButtonPressMask,GrabModeSync,GrabModeSync,None,None);
	if (!restored && XGetTransientForHint(dpy,w,&trans) && trans) { Client *p=wintoclient(trans); c->isfloating=1; if(p){ c->mon=p->mon; c->tag=p->tag; m=&mons[c->mon]; } }
	{
		XSizeHints fh;
		long fm;
		int fixed = XGetWMNormalHints(dpy,w,&fh,&fm) && (fh.flags&PMinSize) && (fh.flags&PMaxSize) && fh.min_width==fh.max_width && fh.min_height==fh.max_height;
		if (!restored && (fixed || atoms_has(dpy,w,atoms.net[NetWMWindowType],atoms.net[NetWMWindowTypeDialog]))) c->isfloating=1;
	}
	if (atoms_has(dpy,w,atoms.net[NetWMState],atoms.net[NetWMStateFullscreen])) { if(!c->isfullscreen) c->oldfloating=c->isfloating; c->isfullscreen=1; c->isfloating=1; }
	attach(c); icccm_set_wm_state(dpy,c->win,NormalState);
	if (c->isfullscreen) { ewmh_set_fullscreen(dpy,w,1); resizeclient(c,m->x,m->y,m->w,m->h); }
	else if (c->isfloating) { if (restored) resizeclient(c,c->x,c->y,c->w,c->h); else floatcenter(c,c->w,c->h); }
	if (visible(c,&mons[c->mon])) { c->hidden=0; if(!c->isfullscreen && !c->isfloating) arrange(m); XMapWindow(dpy,w); if(c->isfloating||c->isfullscreen) XRaiseWindow(dpy,w); }
	else { c->hidden=1; if (wa->map_state==IsViewable) { c->ignore_unmap++; XUnmapWindow(dpy,c->win); } icccm_set_wm_state(dpy,c->win,IconicState); }
	updateclientlist();
	if (!scanning) { if (c->mon==selmon && visible(c,&mons[selmon])) focus(c); else drawbars(); }
}
static void unmanage(Client *c, int destroyed) {
	Monitor *m=cmon(c);
	if (!destroyed) { c->ignore_unmap++; XUngrabButton(dpy,AnyButton,AnyModifier,c->win); icccm_set_wm_state(dpy,c->win,WithdrawnState); XSetWindowBorderWidth(dpy,c->win,0); XSelectInput(dpy,c->win,NoEventMask); }
	detach(c); unselclient(c); free(c); updateclientlist(); arrange(m); focus(NULL);
}
static void onmaprequest(XEvent *e) { XWindowAttributes wa; XMapRequestEvent *ev=&e->xmaprequest; if(!XGetWindowAttributes(dpy,ev->window,&wa) || wa.override_redirect) return; if(!wintoclient(ev->window)) manage(ev->window,&wa); }
static void onconfigurerequest(XEvent *e) {
	XConfigureRequestEvent *ev=&e->xconfigurerequest; Client *c=wintoclient(ev->window);
	if (c) {
		if (c->isfullscreen) resizeclient(c,c->x,c->y,c->w,c->h);
		else if (c->isfloating) { int nx=c->x,ny=c->y,nw=c->w,nh=c->h; if(ev->value_mask&CWX) nx=ev->x; if(ev->value_mask&CWY) ny=ev->y; if(ev->value_mask&CWWidth) nw=ev->width; if(ev->value_mask&CWHeight) nh=ev->height; resizeclient(c,nx,ny,nw,nh); }
		else sendconfigure(c);
	} else { XWindowChanges wc; wc.x=ev->x; wc.y=ev->y; wc.width=ev->width; wc.height=ev->height; wc.border_width=ev->border_width; wc.sibling=ev->above; wc.stack_mode=ev->detail; XConfigureWindow(dpy,ev->window,(unsigned int)ev->value_mask,&wc); }
}
static void onconfigurenotify(XEvent *e) {
	XConfigureEvent *ev = &e->xconfigure;
	if (ev->window != root || (ev->width == sw && ev->height == sh)) return;
	sw = ev->width; sh = ev->height;
	updategeom();
	arrangemons();
	showhideall();
	drawbars();
}
static void onpropertynotify(XEvent *e) {
	XPropertyEvent *ev=&e->xproperty; Client *c=wintoclient(ev->window);
	if (!c) { if(ev->window==root && ev->atom==XA_WM_NAME){ statusdirty=1; drawbars(); } else if (ev->atom==atoms.net[NetWMStrut] || ev->atom==atoms.net[NetWMStrutPartial] || ev->atom==atoms.net[NetWMWindowType]) { applystruts(); arrangemons(); showhideall(); } return; }
	if (ev->atom==XA_WM_NAME || ev->atom==atoms.net[NetWMName]) { updatetitle(c); drawbars(); }
	if (ev->atom==atoms.net[NetWMState]) { int fs=atoms_has(dpy,c->win,atoms.net[NetWMState],atoms.net[NetWMStateFullscreen]); if (fs!=c->isfullscreen) { setfullscreen(c,fs); arrange(cmon(c)); } }
	if (ev->atom==atoms.net[NetWMWindowType] && !c->isfloating && atoms_has(dpy,c->win,atoms.net[NetWMWindowType],atoms.net[NetWMWindowTypeDialog])) { Monitor *m=cmon(c); c->isfloating=1; floatcenter(c,c->w,c->h); arrange(m); drawbars(); }
}
static void onunmapnotify(XEvent *e) {
	XUnmapEvent *ev=&e->xunmap; Client *c;
	if (ev->event!=root) return;
	c=wintoclient(ev->window);
	if (!c) { applystruts(); arrangemons(); return; }
	if (c->ignore_unmap>0) { c->ignore_unmap--; return; }
	unmanage(c,0);
}
static void ondestroynotify(XEvent *e) { XDestroyWindowEvent *ev=&e->xdestroywindow; Client *c; if (ev->event!=root) return; c=wintoclient(ev->window); if(c) unmanage(c,1); else { applystruts(); arrangemons(); } }
static void killwin(Client *c);
static void holdhover(void);
static void onclientmessage(XEvent *e) {
	XClientMessageEvent *cm=&e->xclient; Client *c=wintoclient(cm->window);
	if (cm->message_type==atoms.net[NetCloseWindow]) { killwin(c); return; }
	if (!c) return;
	if (cm->message_type==atoms.net[NetActiveWindow]) {
		int vis=visible(c,cmon(c));
		if (!vis || selmon!=c->mon) { if(mons[selmon].sel) setborder(mons[selmon].sel,0); selmon=c->mon; holdhover(); if(!vis){ mons[selmon].tag=c->tag; arrange(&mons[selmon]); showhideall(); } }
		focus(c); if (mons[selmon].layout==1) arrange(&mons[selmon]); return;
	}
	{ Atom fs=atoms.net[NetWMStateFullscreen]; long a=cm->data.l[0]; if (cm->message_type!=atoms.net[NetWMState] || ((Atom)cm->data.l[1]!=fs && (Atom)cm->data.l[2]!=fs) || a<0 || a>2) return;
		if (a==1) setfullscreen(c,1); else if (a==0) setfullscreen(c,0); else setfullscreen(c,!c->isfullscreen); arrange(cmon(c)); if (c->isfloating||c->isfullscreen) XRaiseWindow(dpy,c->win); }
}
static void onexpose(XEvent *e) { for (int i=0;i<nmons;i++) if (e->xexpose.window==mons[i].barwin) { if(e->xexpose.count==0) drawbar(&mons[i],extstatus); return; } }
static void onfocusin(XEvent *e) { XFocusChangeEvent *ev=&e->xfocus; if (ev->mode==NotifyGrab || ev->mode==NotifyUngrab) return; if (mons[selmon].sel && ev->window!=mons[selmon].sel->win) focus(mons[selmon].sel); }
static void holdhover(void) {
	if (ptrvalid) { hoverx = ptrx; hovery = ptry; skiphover = 1; return; }
	{ Window d1,d2; int di; unsigned du; skiphover = XQueryPointer(dpy,root,&d1,&d2,&hoverx,&hovery,&di,&di,&du) ? 1 : 0; if (skiphover) { ptrx=hoverx; ptry=hovery; ptrvalid=1; } }
}
static void onenterwindow(XEvent *e) {
	XCrossingEvent *ev = &e->xcrossing;
	Client *c; Monitor *m;
	if (!hoverfocus || dragging || ev->mode != NotifyNormal || ev->detail == NotifyInferior) return;
	while (XCheckTypedEvent(dpy, EnterNotify, e))
		ev = &e->xcrossing;
	ptrx = ev->x_root; ptry = ev->y_root; ptrvalid = 1;
	if (skiphover) {
		if (ptrx != hoverx || ptry != hovery) skiphover = 0;
		else return;
	}
	c = wintoclient(ev->window);
	if (!c) return;
	m = cmon(c);
	if (!visible(c,m) || (mons[selmon].sel == c && selmon == c->mon)) return;
	if (selmon != c->mon) { if (mons[selmon].sel) setborder(mons[selmon].sel, 0); selmon = c->mon; }
	focus(c);
}
static void onkeypress(XEvent *e) { KeySym ks=XLookupKeysym(&e->xkey,0); unsigned int st=CLEANMASK(e->xkey.state); for(size_t i=0;i<LENGTH(keys);i++) if(ks==keys[i].keysym && st==CLEANMASK(keys[i].mod)){ if(keys[i].func) keys[i].func(&keys[i].arg); return; } }
static void handle(XEvent *e); static int wintomon(void);
static void onbuttonpress(XEvent *e) {
	XButtonEvent *ev=&e->xbutton;
	ptrx = ev->x_root; ptry = ev->y_root; ptrvalid = 1;
	for (int i=0;i<nmons;i++) { Monitor *m=&mons[i];
		if (ev->window!=m->barwin) continue;
		if (CLEANMASK(ev->state)!=0 || ev->button!=Button1) return;
		if (selmon!=i) { if(mons[selmon].sel) setborder(mons[selmon].sel,0); selmon=i; focus(NULL); }
		if (m->modew && ev->x>=m->modex && ev->x<m->modex+m->modew) { togglefloating(NULL); }
		else for (int t=0;t<9;t++) if (m->tagw[t] && ev->x>=m->tagx[t] && ev->x<m->tagx[t]+m->tagw[t]) { Arg a={.i=t}; view(&a); break; }
		return;
	}
	Client *c=wintoclient(ev->window); if(!c) return;
	if (c->mon!=selmon && mons[selmon].sel) setborder(mons[selmon].sel,0);
	selmon=c->mon; focus(c);
	if (c->isfloating || c->isfullscreen) XRaiseWindow(dpy,c->win);
	if (CLEANMASK(ev->state)!=MOD || (ev->button!=Button1 && ev->button!=Button3) || c->isfullscreen) { XAllowEvents(dpy,ReplayPointer,CurrentTime); return; }
	{ Monitor *m=cmon(c); if (!c->isfloating) { c->isfloating=1; arrange(m); drawbars(); XRaiseWindow(dpy,c->win); } }
	{ Window cw=c->win; int ox=c->x,oy=c->y,ow=c->w,oh=c->h,sx=ev->x_root,sy=ev->y_root,button=ev->button; XEvent e2; int done=0;
		if (XGrabPointer(dpy,root,False,ButtonPressMask|ButtonReleaseMask|PointerMotionMask,GrabModeAsync,GrabModeAsync,None,None,CurrentTime)!=GrabSuccess) return;
		dragging=1;
		while (!done && !XNextEvent(dpy,&e2)) {
			if (e2.type==MotionNotify) {
				while (XCheckTypedEvent(dpy, MotionNotify, &e2)) {}
				ptrx = e2.xmotion.x_root; ptry = e2.xmotion.y_root; ptrvalid = 1;
				if (!wintoclient(cw)) break;
				if (button == Button1)
					resizeclient(c, ox+(e2.xmotion.x_root-sx), oy+(e2.xmotion.y_root-sy), c->w, c->h);
				else
					resizeclient(c, c->x, c->y, MAX(60,ow+(e2.xmotion.x_root-sx)), MAX(40,oh+(e2.xmotion.y_root-sy)));
				XFlush(dpy);
			} else if (e2.type==ButtonRelease) {
				if ((int)e2.xbutton.button == button) done = 1;
			} else if (e2.type==ButtonPress || e2.type==KeyPress || e2.type==KeyRelease) {
			} else {
				handle(&e2);
				if (!wintoclient(cw)) break;
			}
		}
		dragging=0; XUngrabPointer(dpy,CurrentTime); if(!wintoclient(cw)) return;
		saveclientstate(c);
		{ int nm=wintomon(); if(nm!=c->mon){ detach(c); unselclient(c); c->mon=nm; c->tag=mons[nm].tag; attach(c); selmon=nm; saveclientstate(c); arrangemons(); } }
		focus(c);
	}
}
static void onmapping(XEvent *e) { XRefreshKeyboardMapping(&e->xmapping); grabkeys(); }
static void handle(XEvent *e) {
	static void (*const h[])(XEvent*) = {
		[MapRequest]=onmaprequest,[ConfigureRequest]=onconfigurerequest,[ConfigureNotify]=onconfigurenotify,[PropertyNotify]=onpropertynotify,
		[UnmapNotify]=onunmapnotify,[DestroyNotify]=ondestroynotify,[ClientMessage]=onclientmessage,[KeyPress]=onkeypress,
		[ButtonPress]=onbuttonpress,[FocusIn]=onfocusin,[EnterNotify]=onenterwindow,[Expose]=onexpose,[MappingNotify]=onmapping,
	};
	if (e->type>=0 && e->type < (int)LENGTH(h) && h[e->type]) h[e->type](e);
}
static int wintomon(void) {
	int x,y,di; unsigned du; Window dw;
	if (XQueryPointer(dpy,root,&dw,&dw,&x,&y,&di,&di,&du)) for (int i=0;i<nmons;i++) if (x>=mons[i].wx && x<mons[i].wx+mons[i].ww && y>=mons[i].wy && y<mons[i].wy+mons[i].wh) return i;
	return selmon;
}
static Client *dirclient(Monitor *m, Client *cur, int dir, int incfloat) {
	int cx=cur->x+cur->w/2, cy=cur->y+cur->h/2, horiz=dir<2, pos=dir&1; Client *best=NULL,*rel=NULL,*wrap=NULL,*fb=NULL; long bestd=0x7fffffffL,reld=0x7fffffffL,wrapd=-1,fbd=0x7fffffffL;
	for (Client *c=m->clients;c;c=c->next) {
		int dx,dy,prim,perp,gap; long dist;
		if (c==cur || !visible(c,m) || (!incfloat && c->isfloating)) continue;
		dx=(c->x+c->w/2)-cx; dy=(c->y+c->h/2)-cy; prim=horiz?dx:dy; perp=horiz?dy:dx;
		if (pos?prim>0:prim<0) {
			gap=horiz?(pos?c->x-(cur->x+cur->w):cur->x-(c->x+c->w)):(pos?c->y-(cur->y+cur->h):cur->y-(c->y+c->h));
			if(gap<0) gap=0;
			dist=(long)gap*4L + (long)ABS(perp)*2L + ABS(prim);
			if(ABS(prim)*2>=ABS(perp) && dist<bestd){
				bestd=dist;
				best=c;
			}
			if(dist<reld){
				reld=dist;
				rel=c;
			}
			continue;
		}
		if (prim==0) { dist=(long)ABS(perp); if(dist>0 && c->x<cur->x+cur->w && cur->x<c->x+c->w && c->y<cur->y+cur->h && cur->y<c->y+c->h && dist<fbd){fbd=dist; fb=c;} continue; }
		dist=(long)ABS(prim)*2L - ABS(perp); if(dist>wrapd){wrapd=dist; wrap=c;}
	}
	return best?best:rel?rel:wrap?wrap:fb;
}
static void focusdir(const Arg *a) { Monitor *m=&mons[selmon]; Client *c=m->sel,*n; if(!c||!visible(c,m)){ focus(NULL); return; } n=dirclient(m,c,a->i,1); if(!n){ Arg b={.i=(a->i==1||a->i==3)?1:-1}; focusnext(&b); return; } holdhover(); focus(n); if(m->layout==1) arrange(m); }
static void focusnext(const Arg *a) {
	Monitor *m=&mons[selmon]; Client *c=m->sel,*n=NULL,*p;
	if (!c||!visible(c,m)) { focus(NULL); return; }
	if (a->i>=0) { for (n=c->next;n;n=n->next) if (visible(n,m)) break; if (!n) for (n=m->clients;n&&n!=c;n=n->next) if (visible(n,m)) break; }
	else { for (p=m->clients;p&&p!=c;p=p->next) if (visible(p,m)) n=p; if (!n) for (p=m->clients;p;p=p->next) if (p!=c && visible(p,m)) n=p; }
	if (n) { holdhover(); focus(n); if (m->layout==1) arrange(m); }
}
static void movewindir(const Arg *a) {
	Monitor *m=&mons[selmon]; Client *c=m->sel,*n; if(!c||c->isfullscreen) return;
	if (c->isfloating) { int nx=c->x,ny=c->y; if(a->i==0) nx-=32; if(a->i==1) nx+=32; if(a->i==2) ny-=32; if(a->i==3) ny+=32; holdhover(); resizeclient(c,nx,ny,c->w,c->h); return; }
	n=dirclient(m,c,a->i,0);
	if (!n) {
		Client *p=NULL,*nx=NULL,*q;
		for(q=m->clients;q;q=q->next){
			if(!visible(q,m)||q->isfloating||q->isfullscreen) continue;
			if(q==c) break;
			p=q;
		}
		if(q==c) for(nx=c->next;nx;nx=nx->next) if(visible(nx,m)&&!nx->isfloating&&!nx->isfullscreen) break;
		n=(a->i==1||a->i==3)?nx:p;
	}
	if (!n) return;
	{
		Client **pc=&m->clients, **pn=&m->clients;
		while(*pc && *pc!=c) pc=&(*pc)->next;
		while(*pn && *pn!=n) pn=&(*pn)->next;
		if(*pc && *pn && *pc!=*pn){
			if(c->next==n){
				*pc=n;
				c->next=n->next;
				n->next=c;
			} else if(n->next==c){
				*pn=c;
				n->next=c->next;
				c->next=n;
			} else {
				Client *tmp=c->next;
				c->next=n->next;
				n->next=tmp;
				tmp=*pc;
				*pc=*pn;
				*pn=tmp;
			}
		}
	}
	saveclientstate(c); saveclientstate(n); updateclientlist(); holdhover(); arrange(m); focus(c);
}
static void resizewin(const Arg *a) {
	Monitor *m=&mons[selmon]; Client *c=m->sel;
	if (!c || c->isfullscreen) return;
	if (c->isfloating) { int nw=c->w,nh=c->h; if(a->i==0) nw-=32; if(a->i==1) nw+=32; if(a->i==2) nh-=32; if(a->i==3) nh+=32; resizeclient(c,c->x,c->y,MAX(nw,80),MAX(nh,50)); return; }
	{
		Client *pv=NULL,*nx=NULL,*q;
		int ismaster=0,passed=0,seen=0;
		for(q=m->clients;q;q=q->next){
			if(!visible(q,m)||q->isfloating||q->isfullscreen) continue;
			if(!seen){
				seen=1;
				if(q==c){
					ismaster=1;
					passed=1;
				}
				continue;
			}
			if(q==c){
				passed=1;
				continue;
			}
			if(!passed) pv=q;
			else if(!nx) nx=q;
		}
	if (a->i==2 || a->i==3) {
		Client *o=NULL;
		int cd=0,od=0;
		if(ismaster) return;
		if(a->i==2){
			if(pv){
				o=pv;
				cd=10;
				od=-10;
			} else if(nx){
				o=nx;
				cd=-10;
				od=10;
			}
		} else {
			if(nx){
				o=nx;
				cd=10;
				od=-10;
			} else if(pv){
				o=pv;
				cd=-10;
				od=10;
			}
		}
		if(!o) return;
		c->vw=CLAMP(c->vw+cd,40,250);
		o->vw=CLAMP(o->vw+od,40,250);
		saveclientstate(c);
		saveclientstate(o);
	}
	  else { m->mfact = CLAMP(m->mfact + (a->i==1?0.02f:-0.02f), 0.1f, 0.9f); savetags(); } }
	arrange(m);
}
static void togglefloating(const Arg *a) {
	(void)a;
	Client *c=mons[selmon].sel;
	Monitor *m=&mons[selmon];
	if(!c) return;
	if(c->isfullscreen) setfullscreen(c,0);
	c->isfloating=!c->isfloating;
	if(c->isfloating){
		floatcenter(c,MAX(m->ww*2/3,200),MAX(m->wh*2/3,150));
		XRaiseWindow(dpy,c->win);
	}
	arrange(m);
	drawbars();
}
static void spawncmd(const Arg *a) { if(!a||!a->v) return; if(fork()==0){ if(dpy) close(ConnectionNumber(dpy)); setsid(); signal(SIGCHLD,SIG_DFL); execvp(a->v[0],(char*const*)a->v); perror(a->v[0]); _exit(127);} }
static void killwin(Client *c) { if(!c) return; if(atoms_has(dpy,c->win,atoms.wm[WmProtocols],atoms.wm[WmDeleteWindow])){ send_protocol(dpy,c->win,atoms.wm[WmDeleteWindow]); c->close_deadline=now_ms()+CLOSE_TIMEOUT_MS; } else XKillClient(dpy,c->win); }
static void killclient(const Arg *a) { (void)a; killwin(mons[selmon].sel); }
static void quitwm(const Arg *a) { (void)a; running=0; }
static void reloadwm(const Arg *a) { (void)a; reloading=1; running=0; }
static void togglefullscreen(const Arg *a) { (void)a; Client *c=mons[selmon].sel; if(c){ setfullscreen(c,!c->isfullscreen); arrange(cmon(c)); } }
static void togglebar(const Arg *a) { (void)a; if(!usebar) return; showbar=!showbar; applystruts(); arrangemons(); showhideall(); drawbars(); }
static void togglelayout(const Arg *a) { (void)a; Monitor *m=&mons[selmon]; m->layout=!m->layout; arrange(m); focus(NULL); drawbars(); }
static void togglemaster(const Arg *a) { (void)a; mons[selmon].mleft=!mons[selmon].mleft; arrange(&mons[selmon]); }
static void focusmon(const Arg *a) { if(nmons<=1) return; if(mons[selmon].sel) setborder(mons[selmon].sel,0); selmon=(selmon+a->i+nmons)%nmons; holdhover(); focus(NULL); }
static void tagmon(const Arg *a) {
	Client *c=mons[selmon].sel;
	int old,ni;
	if(!c||nmons<=1) return;
	old=selmon;
	ni=(selmon+a->i+nmons)%nmons;
	if(mons[old].sel) setborder(mons[old].sel,0);
	detach(c);
	unselclient(c);
	c->mon=ni;
	c->tag=mons[ni].tag;
	attach(c);
	selmon=ni;
	saveclientstate(c);
	holdhover();
	arrange(&mons[old]);
	arrange(&mons[ni]);
	showhideall();
	focus(c);
}
static void view(const Arg *a) {
	Client *prev;
	if((unsigned)a->i>8) return;
	if(a->i==mons[selmon].tag){
		focus(NULL);
		return;
	}
	prev=mons[selmon].sel;
	mons[selmon].tag=a->i;
	holdhover();
	arrange(&mons[selmon]);
	showhideall();
	if(prev && visible(prev,&mons[selmon])) focus(prev);
	else focus(NULL);
}
static void tag(const Arg *a) { Client *c=mons[selmon].sel; Monitor *m=&mons[selmon]; if(!c || (unsigned)a->i>8 || c->tag==a->i) return; if (m->tagssel[c->tag]==c) m->tagssel[c->tag]=NULL; c->tag=a->i; saveclientstate(c); holdhover(); arrange(m); showhideall(); focus(NULL); }
static int xerror(Display *d, XErrorEvent *ee) { (void)d; (void)ee; return 0; }
static int xerrorstart(Display *d, XErrorEvent *ee) { (void)d; (void)ee; fprintf(stderr,"lswm: another window manager is already running\n"); exit(1); return 0; }
static void scan(void) {
	unsigned int num; Window d1,d2,*wins=NULL; XWindowAttributes wa; Client *ac=NULL;
	if (!XQueryTree(dpy,root,&d1,&d2,&wins,&num)) return;
	scanning=1;
	for (unsigned int i=0;i<num;i++) { long d[10]; if(!XGetWindowAttributes(dpy,wins[i],&wa) || wa.override_redirect) continue; if(wa.map_state!=IsViewable && !readclientstate(wins[i],d)) continue; if(!wintoclient(wins[i])) manage(wins[i],&wa); }
	scanning=0; if(wins) XFree(wins);
	for (int i=0;i<nmons;i++) { Client *c=mons[i].clients,*nx; mons[i].clients=NULL; while(c){ Client **pp=&mons[i].clients; nx=c->next; while(*pp && (*pp)->ord <= c->ord) pp=&(*pp)->next; c->next=*pp; *pp=c; c=nx; } }
	{ unsigned char *p=NULL; unsigned long n=0; int fmt=0; if(atoms_get(dpy,root,atoms.net[NetActiveWindow],XA_WINDOW,&p,&n,&fmt) && p && n && fmt==32) ac=wintoclient((Window)((long*)p)[0]); if(p) XFree(p); }
	if (ac) { selmon=ac->mon; mons[selmon].tag=ac->tag; mons[selmon].sel=ac; mons[selmon].tagssel[ac->tag]=ac; }
	arrangemons(); showhideall(); focus(ac);
}
static void setup(void) {
	screen=DefaultScreen(dpy); root=RootWindow(dpy,screen); sw=DisplayWidth(dpy,screen); sh=DisplayHeight(dpy,screen);
	atoms_init(&atoms,dpy); showbar=bar; usebar=bar;
	memset(&borders,0,sizeof(borders)); borders.cmap=DefaultColormap(dpy,screen); borders.width=borderpx;
	{ XColor c; if (XParseColor(dpy,borders.cmap,col_sel,&c)&&XAllocColor(dpy,borders.cmap,&c)) borders.focused=c.pixel; else borders.focused=WhitePixel(dpy,screen);
	  if (XParseColor(dpy,borders.cmap,col_norm,&c)&&XAllocColor(dpy,borders.cmap,&c)) borders.unfocused=c.pixel; else borders.unfocused=BlackPixel(dpy,screen); }
	defcurs=XCreateFontCursor(dpy,XC_left_ptr); XDefineCursor(dpy,root,defcurs);
	if (usebar) { xfont = font[0]?XftFontOpenName(dpy,screen,font):NULL; if(!xfont) xfont=XftFontOpenName(dpy,screen,"monospace"); if(!xfont) xfont=XftFontOpenName(dpy,screen,"fixed"); }
	if (xfont) { bar_h=xfont->ascent+xfont->descent+2*(int)barpad; { const char *specs[]={col_bg,col_fg,col_sel,col_selfg,col_status,col_occ}; for(size_t i=0;i<LENGTH(barcols);i++) allocxft(barcols[i],specs[i]); } }
	updategeom();
	{ XSetWindowAttributes wa={0}; wa.event_mask=SubstructureRedirectMask|SubstructureNotifyMask|StructureNotifyMask|PropertyChangeMask; XChangeWindowAttributes(dpy,root,CWEventMask,&wa); }
	wmcheckwin=XCreateSimpleWindow(dpy,root,0,0,1,1,0,0,0);
	atoms_set_window(dpy,wmcheckwin,atoms.net[NetSupportingWMCheck],wmcheckwin);
	XChangeProperty(dpy,wmcheckwin,atoms.net[NetWMName],atoms.utf8,8,PropModeReplace,(const unsigned char*)"lswm",4);
	atoms_set_window(dpy,root,atoms.net[NetSupportingWMCheck],wmcheckwin);
	{
		static const int ids[] = {
			NetSupported, NetWMName, NetWMState, NetWMStateFullscreen,
			NetActiveWindow, NetWMWindowType, NetWMWindowTypeDialog,
			NetWMWindowTypeDock, NetWMWindowTypeDesktop, NetClientList,
			NetCurrentDesktop, NetNumberOfDesktops, NetWMStrut,
			NetWMStrutPartial, NetWorkarea, NetSupportingWMCheck, NetCloseWindow
		};
		Atom sup[LENGTH(ids)];
		for (size_t i=0;i<LENGTH(ids);i++) sup[i]=atoms.net[ids[i]];
		atoms_set_atoms(dpy,root,atoms.net[NetSupported],sup,(int)LENGTH(sup));
	}
	atoms_set_cardinal(dpy,root,atoms.net[NetNumberOfDesktops],WS);
	grabkeys(); XFlush(dpy);
}
static void cleanup(void) {
	savetags();
	for (int i=0;i<nmons;i++) { if(mons[i].pix) XFreePixmap(dpy,mons[i].pix); if(mons[i].gc) XFreeGC(dpy,mons[i].gc); if(mons[i].barwin) XDestroyWindow(dpy,mons[i].barwin); for(Client *c=mons[i].clients;c;){ Client *nx=c->next; free(c); c=nx; } }
	free(mons); mons=NULL; nmons=0;
	XUngrabKey(dpy,AnyKey,AnyModifier,root); if(defcurs) XFreeCursor(dpy,defcurs);
	if (xfont) { Visual *vis=DefaultVisual(dpy,screen); Colormap cm=DefaultColormap(dpy,screen); for(size_t i=0;i<LENGTH(barcols);i++) XftColorFree(dpy,vis,cm,barcols[i]); XftFontClose(dpy,xfont); xfont=NULL; }
	if (wmcheckwin) { XDeleteProperty(dpy,root,atoms.net[NetSupportingWMCheck]); XDestroyWindow(dpy,wmcheckwin); wmcheckwin=None; }
	XSetInputFocus(dpy,PointerRoot,RevertToPointerRoot,CurrentTime);
	if (!reloading) XDeleteProperty(dpy,root,atoms.net[NetActiveWindow]);
	XSelectInput(dpy,root,NoEventMask); if (borders.focused||borders.unfocused) XFreeColors(dpy,borders.cmap,(unsigned long[]){borders.focused,borders.unfocused},2,0); XSync(dpy,False); XCloseDisplay(dpy); dpy=NULL;
}
static int closetimeouts(void) {
	long now=now_ms(), best=-1;
	for (int i=0;i<nmons;i++) for (Client *c=mons[i].clients;c;c=c->next) { long left; if(c->close_deadline<=0) continue; if(now>=c->close_deadline){ XKillClient(dpy,c->win); c->close_deadline=0; continue; } left=c->close_deadline-now; if(best<0||left<best) best=left; }
	return best<0 ? -1 : (best>60000?60000:(int)best);
}
static void run(void) {
	XEvent ev;
	while (running) {
		while (XPending(dpy)) { XNextEvent(dpy,&ev); handle(&ev); }
		XFlush(dpy);
		if (!running) break;
		struct pollfd pfd = { .fd = ConnectionNumber(dpy), .events = POLLIN };
		int n = poll(&pfd, 1, closetimeouts());
		if (n < 0) { if (errno==EINTR) continue; fprintf(stderr,"lswm: poll failed\n"); exit(1); }
		if (n == 0) continue;
		if (pfd.revents & (POLLHUP|POLLERR)) break;
		if (pfd.revents & POLLIN) { XEventsQueued(dpy,QueuedAfterReading); while (XQLength(dpy)) { XNextEvent(dpy,&ev); handle(&ev); } }
	}
}
static void on_signal(int sig) { (void)sig; running=0; }
int main(int argc, char **argv) {
	struct sigaction sa; (void)argc;
	signal(SIGCHLD,SIG_IGN); memset(&sa,0,sizeof(sa)); sa.sa_handler=on_signal; sigemptyset(&sa.sa_mask); sigaction(SIGINT,&sa,NULL); sigaction(SIGTERM,&sa,NULL);
	dpy=XOpenDisplay(NULL); if(!dpy){ fprintf(stderr,"lswm: cannot open display\n"); return 1; }
	XSetErrorHandler(xerrorstart); XSelectInput(dpy,DefaultRootWindow(dpy),SubstructureRedirectMask); XSync(dpy,False); XSetErrorHandler(xerror);
	setup(); scan(); run(); cleanup();
	if (reloading) { char self[4096]=""; ssize_t n=readlink("/proc/self/exe",self,sizeof(self)-1); const char *p=(n>0)?(self[n]='\0',self):argv[0]; execv(p,argv); execvp(argv[0],argv); fprintf(stderr,"lswm: cannot re-exec for reload\n"); return 1; }
	return 0;
}

