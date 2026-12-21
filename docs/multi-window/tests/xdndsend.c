/* xdndsend.c: drops one file on an X11 window with the XDND protocol (test helper for harness11.py).
   Usage: xdndsend <window id> <root x> <root y> <uri> */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void send_msg(Display *d, Window to, Atom type, long l0, long l1, long l2, long l3, long l4) {
    XEvent e;
    memset(&e, 0, sizeof(e));
    e.xclient.type = ClientMessage;
    e.xclient.display = d;
    e.xclient.window = to;
    e.xclient.message_type = type;
    e.xclient.format = 32;
    e.xclient.data.l[0] = l0;
    e.xclient.data.l[1] = l1;
    e.xclient.data.l[2] = l2;
    e.xclient.data.l[3] = l3;
    e.xclient.data.l[4] = l4;
    XSendEvent(d, to, False, NoEventMask, &e);
    XFlush(d);
}

int main(int argc, char **argv) {
    if (argc < 5)
        return 2;
    Display *d = XOpenDisplay(NULL);
    if (!d)
        return 3;
    Window target = strtoul(argv[1], NULL, 0);
    int x = atoi(argv[2]), y = atoi(argv[3]);
    const char *uri = argv[4];
    Window src = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
    Atom XdndEnter = XInternAtom(d, "XdndEnter", False), XdndPosition = XInternAtom(d, "XdndPosition", False);
    Atom XdndStatus = XInternAtom(d, "XdndStatus", False), XdndDrop = XInternAtom(d, "XdndDrop", False);
    Atom XdndFinished = XInternAtom(d, "XdndFinished", False), XdndLeave = XInternAtom(d, "XdndLeave", False);
    Atom XdndSelection = XInternAtom(d, "XdndSelection", False), XdndActionCopy = XInternAtom(d, "XdndActionCopy", False);
    Atom uriList = XInternAtom(d, "text/uri-list", False);
    XSetSelectionOwner(d, XdndSelection, src, CurrentTime);
    send_msg(d, target, XdndEnter, src, 5L << 24, uriList, None, None);
    send_msg(d, target, XdndPosition, src, 0, ((long)x << 16) | y, CurrentTime, XdndActionCopy);
    int dropped = 0, finished = 0;
    time_t start = time(NULL);
    while (!finished && time(NULL) - start < 5) {
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == ClientMessage && e.xclient.message_type == XdndStatus && !dropped) {
                if (!(e.xclient.data.l[1] & 1)) { // not accepted
                    send_msg(d, target, XdndLeave, src, 0, 0, 0, 0);
                    printf("refused\n");
                    return 1;
                }
                send_msg(d, target, XdndDrop, src, 0, CurrentTime, 0, 0);
                dropped = 1;
            } else if (e.type == SelectionRequest) {
                XSelectionRequestEvent *r = &e.xselectionrequest;
                XChangeProperty(d, r->requestor, r->property, r->target, 8, PropModeReplace, (const unsigned char *)uri, strlen(uri));
                XEvent n;
                memset(&n, 0, sizeof(n));
                n.xselection.type = SelectionNotify;
                n.xselection.display = d;
                n.xselection.requestor = r->requestor;
                n.xselection.selection = r->selection;
                n.xselection.target = r->target;
                n.xselection.property = r->property;
                n.xselection.time = r->time;
                XSendEvent(d, r->requestor, False, NoEventMask, &n);
                XFlush(d);
            } else if (e.type == ClientMessage && e.xclient.message_type == XdndFinished) {
                finished = 1;
            }
        }
        struct timespec ts = {0, 10000000};
        nanosleep(&ts, NULL);
    }
    printf(finished ? "dropped\n" : "timeout\n");
    return finished ? 0 : 1;
}
