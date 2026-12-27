// fakewm: a tiny reparenting EWMH window manager for testing _SCREENMOVE _MIDDLE under Xvfb.
// - frames every top-level window: 4 px borders, 30 px title bar (_NET_FRAME_EXTENTS 4,4,30,4)
// - _NET_WORKAREA on the root: a 40 px panel at the top of the screen
// - applies resizes, and reports the frame extents of new windows, only after DELAY_MS
//   (like a real WM, the geometry is not final when the client's request returns)
// - honours StaticGravity (GLFW): a requested position is the client origin
// - minimize/restore (ICCCM): WM_CHANGE_STATE IconicState hides the frame and sets WM_STATE Iconic;
//   a MapRequest of a minimized window (what a taskbar click or glfwRestoreWindow does) restores it
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>

#define BL 4
#define BR 4
#define BT 30
#define BB 4
#define PANEL 40
#ifndef DELAY_MS
#define DELAY_MS 150
#endif
#define MAXW 64

typedef struct {
    Window client, frame;
    int used;
    int pendW, pendH;      // resize waiting for DELAY_MS
    long long resizeAt;    // ms, 0 = none
    long long extentsAt;   // ms, 0 = done
    int iconic;
} Client;

static Display *dpy;
static Window root;
static Client cl[MAXW];
static Atom aExtents, aWorkarea, aCardinal, aWMState, aChangeState;

static void set_wm_state(Window w, long state) { // ICCCM WM_STATE: 1 = Normal, 3 = Iconic
    long v[2] = {state, None};
    XChangeProperty(dpy, w, aWMState, aWMState, 32, PropModeReplace, (unsigned char *)v, 2);
}

static long long now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

static Client *find(Window w) {
    for (int i = 0; i < MAXW; i++)
        if (cl[i].used && (cl[i].client == w || cl[i].frame == w))
            return &cl[i];
    return NULL;
}

static void send_configure(Client *c) {
    if (c->resizeAt)
        return; // a pending resize sends the confirmation (with the new size) when it is applied
    XWindowAttributes a;
    XGetWindowAttributes(dpy, c->frame, &a);
    XWindowAttributes ca;
    XGetWindowAttributes(dpy, c->client, &ca);
    XConfigureEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = ConfigureNotify;
    ev.event = c->client;
    ev.window = c->client;
    ev.x = a.x + BL;
    ev.y = a.y + BT;
    ev.width = ca.width;
    ev.height = ca.height;
    XSendEvent(dpy, c->client, False, StructureNotifyMask, (XEvent *)&ev);
}

static void manage(Window w) {
    Client *c = find(w);
    if (!c) {
        for (int i = 0; i < MAXW; i++)
            if (!cl[i].used) {
                c = &cl[i];
                break;
            }
        if (!c)
            return;
        memset(c, 0, sizeof(*c));
        c->used = 1;
        c->client = w;
        XWindowAttributes a;
        XGetWindowAttributes(dpy, w, &a);
        c->frame = XCreateSimpleWindow(dpy, root, a.x - BL, a.y - BT, a.width + BL + BR, a.height + BT + BB, 0, 0, 0x404060);
        XSelectInput(dpy, c->frame, SubstructureRedirectMask | SubstructureNotifyMask);
        XSelectInput(dpy, w, StructureNotifyMask | PropertyChangeMask);
        XReparentWindow(dpy, w, c->frame, BL, BT);
        c->extentsAt = now_ms() + DELAY_MS;
    }
    c->iconic = 0;
    XMapWindow(dpy, c->frame);
    XMapWindow(dpy, w);
    set_wm_state(w, 1);
}

static void iconify(Window w) {
    Client *c = find(w);
    if (!c || c->iconic)
        return;
    c->iconic = 1;
    XUnmapWindow(dpy, c->client); // ICCCM: the WM unmaps a minimized window; mapping it again restores it
    XUnmapWindow(dpy, c->frame);
    set_wm_state(c->client, 3);
}

static void apply_due(void) {
    long long t = now_ms();
    for (int i = 0; i < MAXW; i++) {
        Client *c = &cl[i];
        if (!c->used)
            continue;
        if (c->extentsAt && t >= c->extentsAt) {
            long ext[4] = {BL, BR, BT, BB};
            XChangeProperty(dpy, c->client, aExtents, aCardinal, 32, PropModeReplace, (unsigned char *)ext, 4);
            c->extentsAt = 0;
        }
        if (c->resizeAt && t >= c->resizeAt) {
            if (getenv("FAKEWM_LOG"))
                fprintf(stderr, "apply resize %lx -> %dx%d\n", c->client, c->pendW, c->pendH);
            XResizeWindow(dpy, c->client, c->pendW, c->pendH);
            XResizeWindow(dpy, c->frame, c->pendW + BL + BR, c->pendH + BT + BB);
            c->resizeAt = 0;
            send_configure(c);
        }
    }
    XFlush(dpy);
}

static int xerr(Display *d, XErrorEvent *e) {
    (void)d;
    (void)e;
    return 0;
}

int main(void) {
    dpy = XOpenDisplay(NULL);
    if (!dpy)
        return 1;
    XSetErrorHandler(xerr);
    root = DefaultRootWindow(dpy);
    aExtents = XInternAtom(dpy, "_NET_FRAME_EXTENTS", False);
    aWorkarea = XInternAtom(dpy, "_NET_WORKAREA", False);
    aCardinal = XA_CARDINAL;
    aWMState = XInternAtom(dpy, "WM_STATE", False);
    aChangeState = XInternAtom(dpy, "WM_CHANGE_STATE", False);
    int sw = DisplayWidth(dpy, DefaultScreen(dpy)), sh = DisplayHeight(dpy, DefaultScreen(dpy));
    long wa[4] = {0, PANEL, sw, sh - PANEL};
    XChangeProperty(dpy, root, aWorkarea, aCardinal, 32, PropModeReplace, (unsigned char *)wa, 4);
    long desk = 0, ndesk = 1;
    XChangeProperty(dpy, root, XInternAtom(dpy, "_NET_CURRENT_DESKTOP", False), aCardinal, 32, PropModeReplace, (unsigned char *)&desk, 1);
    XChangeProperty(dpy, root, XInternAtom(dpy, "_NET_NUMBER_OF_DESKTOPS", False), aCardinal, 32, PropModeReplace, (unsigned char *)&ndesk, 1);
    // EWMH: announce a WM and the properties it supports
    Window check = XCreateSimpleWindow(dpy, root, -10, -10, 1, 1, 0, 0, 0);
    Atom aCheck = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False), aSupported = XInternAtom(dpy, "_NET_SUPPORTED", False);
    XChangeProperty(dpy, root, aCheck, XA_WINDOW, 32, PropModeReplace, (unsigned char *)&check, 1);
    XChangeProperty(dpy, check, aCheck, XA_WINDOW, 32, PropModeReplace, (unsigned char *)&check, 1);
    Atom sup[2] = {aExtents, aWorkarea};
    XChangeProperty(dpy, root, aSupported, XA_ATOM, 32, PropModeReplace, (unsigned char *)sup, 2);
    XSelectInput(dpy, root, SubstructureRedirectMask | SubstructureNotifyMask);
    XSync(dpy, False);
    printf("fakewm ready\n");
    fflush(stdout);
    int fd = ConnectionNumber(dpy);
    for (;;) {
        while (XPending(dpy)) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == MapRequest) {
                if (getenv("FAKEWM_LOG"))
                    fprintf(stderr, "MapRequest win %lx\n", ev.xmaprequest.window);
                manage(ev.xmaprequest.window);
            } else if (ev.type == ConfigureRequest) {
                XConfigureRequestEvent *r = &ev.xconfigurerequest;
                Client *c = find(r->window);
                if (getenv("FAKEWM_LOG"))
                    fprintf(stderr, "ConfigureRequest win %lx managed=%d mask %lx pos %d,%d size %dx%d\n", r->window, c != NULL, r->value_mask, r->x, r->y, r->width, r->height);
                if (!c) { // not managed yet: grant as asked
                    XWindowChanges wc = {r->x, r->y, r->width, r->height, r->border_width, r->above, r->detail};
                    XConfigureWindow(dpy, r->window, r->value_mask, &wc);
                    continue;
                }
                XWindowAttributes fa;
                XGetWindowAttributes(dpy, c->frame, &fa);
                if (r->value_mask & (CWX | CWY)) { // StaticGravity: the request is the client origin
                    int x = (r->value_mask & CWX) ? r->x - BL : fa.x;
                    int y = (r->value_mask & CWY) ? r->y - BT : fa.y;
                    XMoveWindow(dpy, c->frame, x, y);
                }
                if (r->value_mask & (CWWidth | CWHeight)) {
                    XWindowAttributes ca;
                    XGetWindowAttributes(dpy, c->client, &ca);
                    int nw = (r->value_mask & CWWidth) ? r->width : ca.width;
                    int nh = (r->value_mask & CWHeight) ? r->height : ca.height;
                    if (!c->resizeAt || nw != c->pendW || nh != c->pendH) // a repeated request keeps its timer
                        c->resizeAt = now_ms() + DELAY_MS;
                    c->pendW = nw;
                    c->pendH = nh;
                } else {
                    send_configure(c); // move only: confirm now (a resize is confirmed when applied)
                }
            } else if (ev.type == ClientMessage && ev.xclient.message_type == aChangeState) {
                if (getenv("FAKEWM_LOG"))
                    fprintf(stderr, "WM_CHANGE_STATE win %lx state %ld\n", ev.xclient.window, ev.xclient.data.l[0]);
                if (ev.xclient.data.l[0] == 3)
                    iconify(ev.xclient.window);
            } else if (ev.type == UnmapNotify || ev.type == DestroyNotify) {
                Window w = ev.type == UnmapNotify ? ev.xunmap.window : ev.xdestroywindow.window;
                Client *c = find(w);
                if (c && c->client == w) {
                    if (ev.type == DestroyNotify) {
                        XDestroyWindow(dpy, c->frame);
                        c->used = 0;
                    } else {
                        XUnmapWindow(dpy, c->frame);
                    }
                }
            }
        }
        apply_due();
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        struct timeval tv = {0, 10000};
        select(fd + 1, &fds, NULL, NULL, &tv);
    }
}
