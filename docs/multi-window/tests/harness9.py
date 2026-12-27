# harness9.py: _MOUSEMOVE follows _DEST's window (mw9.bas) under fakewm. Usage: python3 harness9.py [./mw9]
import ctypes, subprocess, time, os, sys
D=':87'; HERE=os.path.dirname(os.path.abspath(__file__)); PROG=sys.argv[1] if len(sys.argv)>1 else './mw9'
X=ctypes.CDLL('libX11.so.6')
X.XOpenDisplay.restype=ctypes.c_void_p; X.XOpenDisplay.argtypes=[ctypes.c_char_p]
X.XDefaultRootWindow.restype=ctypes.c_ulong; X.XDefaultRootWindow.argtypes=[ctypes.c_void_p]
X.XQueryTree.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),ctypes.POINTER(ctypes.c_uint)]
X.XGetGeometry.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(ctypes.c_ulong)]+[ctypes.POINTER(ctypes.c_int)]*2+[ctypes.POINTER(ctypes.c_uint)]*4
X.XTranslateCoordinates.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_ulong,ctypes.c_int,ctypes.c_int,ctypes.POINTER(ctypes.c_int),ctypes.POINTER(ctypes.c_int),ctypes.POINTER(ctypes.c_ulong)]
for f in ('state.txt','ack.txt','log.txt'):
    try: os.remove(f)
    except: pass
# fakewm.c: a tiny reparenting EWMH window manager (frame 4/4/30/4, 40 px top panel, delayed resizes)
WM=os.path.join(HERE,'fakewm')
if not os.path.exists(WM) or os.path.getmtime(WM) < os.path.getmtime(WM+'.c'):
    subprocess.run(['gcc','-O2','-o',WM,WM+'.c','-lX11'],check=True)
xv=subprocess.Popen(['Xvfb',D,'-screen','0','1280x720x24','-nolisten','tcp'],stderr=subprocess.DEVNULL); time.sleep(1.5)
env=dict(os.environ,DISPLAY=D)
wm=subprocess.Popen([WM],env=env,stdout=subprocess.PIPE); wm.stdout.readline()
dpy=X.XOpenDisplay(D.encode()); root=X.XDefaultRootWindow(dpy)
def children(w):
    r=ctypes.c_ulong(); p=ctypes.c_ulong(); ch=ctypes.POINTER(ctypes.c_ulong)(); n=ctypes.c_uint()
    X.XQueryTree(dpy,w,ctypes.byref(r),ctypes.byref(p),ctypes.byref(ch),ctypes.byref(n)); return [ch[i] for i in range(n.value)]
def geom(w):
    rr=ctypes.c_ulong(); x=ctypes.c_int(); y=ctypes.c_int(); ww=ctypes.c_uint(); hh=ctypes.c_uint(); b=ctypes.c_uint(); d=ctypes.c_uint()
    X.XGetGeometry(dpy,w,ctypes.byref(rr),ctypes.byref(x),ctypes.byref(y),ctypes.byref(ww),ctypes.byref(hh),ctypes.byref(b),ctypes.byref(d)); return ww.value,hh.value
def clients():
    out={}
    for f in children(root):
        for c in children(f):
            w,h=geom(c); ax=ctypes.c_int(); ay=ctypes.c_int(); ch=ctypes.c_ulong()
            X.XTranslateCoordinates(dpy,c,root,0,0,ctypes.byref(ax),ctypes.byref(ay),ctypes.byref(ch))
            out[(w,h)]=(ax.value,ay.value)
    return out
def expect(w,h):  # outer frame (w+8 x h+34) centred in the work area 0,40 1280x680; client origin inside the frame
    return ((1280-(w+8))//2+4, 40+(680-(h+34))//2+30)
def state():
    try: return int(open('state.txt').read().split()[0])
    except: return -1
def waitstate(n):
    t=time.time()
    while time.time()-t<20:
        if state()==n: return True
        time.sleep(0.05)
    return False

import re
X.XGetWindowProperty.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_ulong,ctypes.c_long,ctypes.c_long,ctypes.c_int,ctypes.c_ulong,
    ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.c_int),ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong))]
X.XInternAtom.restype=ctypes.c_ulong; X.XInternAtom.argtypes=[ctypes.c_void_p,ctypes.c_char_p,ctypes.c_int]
X.XMapWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong]
X.XIconifyWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int]
X.XWarpPointer.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_ulong,ctypes.c_int,ctypes.c_int,ctypes.c_uint,ctypes.c_uint,ctypes.c_int,ctypes.c_int]
X.XFlush.argtypes=[ctypes.c_void_p]; X.XSync.argtypes=[ctypes.c_void_p,ctypes.c_int]
XF=ctypes.CDLL('libXfixes.so.3')
class XFixesCursorImage(ctypes.Structure):
    _fields_=[('x',ctypes.c_short),('y',ctypes.c_short),('width',ctypes.c_ushort),('height',ctypes.c_ushort),('xhot',ctypes.c_ushort),('yhot',ctypes.c_ushort),
              ('cursor_serial',ctypes.c_ulong),('pixels',ctypes.POINTER(ctypes.c_ulong)),('atom',ctypes.c_ulong),('name',ctypes.c_char_p)]
XF.XFixesGetCursorImage.restype=ctypes.POINTER(XFixesCursorImage); XF.XFixesGetCursorImage.argtypes=[ctypes.c_void_p]
def prop(w,name,n=2):
    t=ctypes.c_ulong(); f=ctypes.c_int(); ni=ctypes.c_ulong(); ba=ctypes.c_ulong(); data=ctypes.POINTER(ctypes.c_ulong)()
    if X.XGetWindowProperty(dpy,w,X.XInternAtom(dpy,name.encode(),0),0,n,0,0,ctypes.byref(t),ctypes.byref(f),ctypes.byref(ni),ctypes.byref(ba),ctypes.byref(data))!=0 or not data: return None
    return [data[i] for i in range(ni.value)]
def wins():  # client size -> (client window, frame window)
    return {geom(c):(c,f) for f in children(root) for c in children(f)}
def log():
    try: lines=open('log.txt').read().splitlines()
    except: return []
    out=[]
    for l in lines:
        m=re.match(r'^([A-Z]+[0-9]?)(?=[\s-]|$)(.*)$', l)
        if m: out.append([m.group(1)]+m.group(2).split())
    return out
def rec(tag):
    for l in log():
        if l and l[0]==tag: return [int(float(v)) for v in l[1:]]
    return None
def ack(n): open('ack.tmp','w').write(str(n)+'\n'); os.replace('ack.tmp','ack.txt')

X.XQueryPointer.argtypes=[ctypes.c_void_p,ctypes.c_ulong]+[ctypes.POINTER(ctypes.c_ulong)]*2+[ctypes.POINTER(ctypes.c_int)]*4+[ctypes.POINTER(ctypes.c_uint)]
X.XSetInputFocus.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int,ctypes.c_ulong]
X.XResizeWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_uint,ctypes.c_uint]
X.XCreateSimpleWindow.restype=ctypes.c_ulong
X.XCreateSimpleWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int,ctypes.c_int,ctypes.c_uint,ctypes.c_uint,ctypes.c_uint,ctypes.c_ulong,ctypes.c_ulong]
def pointer():
    r=ctypes.c_ulong(); c=ctypes.c_ulong(); rx=ctypes.c_int(); ry=ctypes.c_int(); wx=ctypes.c_int(); wy=ctypes.c_int(); m=ctypes.c_uint()
    X.XQueryPointer(dpy,root,ctypes.byref(r),ctypes.byref(c),ctypes.byref(rx),ctypes.byref(ry),ctypes.byref(wx),ctypes.byref(wy),ctypes.byref(m))
    return (rx.value,ry.value)
def client(size):
    for f in children(root):
        for c in children(f):
            if geom(c)==size: return c
def origin(c):
    ax=ctypes.c_int(); ay=ctypes.c_int(); ch=ctypes.c_ulong()
    X.XTranslateCoordinates(dpy,c,root,0,0,ctypes.byref(ax),ctypes.byref(ay),ctypes.byref(ch)); return (ax.value,ay.value)
def focus(w): X.XSetInputFocus(dpy,w,1,0); X.XSync(dpy,0); time.sleep(0.4)
def at(c,dx,dy): o=origin(c); return (o[0]+dx,o[1]+dy)
res=[]
def check(name,cond,info=''): res.append(cond); print(('PASS ' if cond else 'FAIL ')+name+(('  '+str(info)) if not cond else ''),flush=True)
other=X.XCreateSimpleWindow(dpy,root,900,500,100,80,0,0,0x808080); X.XMapWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong]; X.XMapWindow(dpy,other); X.XSync(dpy,0)
prog=subprocess.Popen([PROG],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
try:
    check('mw9 started', waitstate(1))
    D,A=rec('H')
    main=client((300,200)); a=client((200,100))
    X.XResizeWindow(dpy,a,400,200); X.XSync(dpy,0); time.sleep(0.6); a=client((400,200))
    check('A stretched to 400x200', a is not None)
    focus(main); ack(1)
    check('mw9 step 2', waitstate(2))
    check('_MOUSEMOVE 50,25,a while main has the focus: pointer at A + (100,50)', pointer()==at(a,100,50), (pointer(),at(a,100,50)))
    p=rec('P1'); check('the move is reported in A image pixels (50,25), no movement', p and p[:3]==[A,50,25] and p[3]==0 and p[4]==0, p)
    focus(a); ack(2)
    check('mw9 step 3', waitstate(3))
    check('_MOUSEMOVE 150,75 into the focused window A: pointer at A + (300,150)', pointer()==at(a,300,150), (pointer(),at(a,300,150)))
    # A move inside the focused window: GLFW on X11 swallows the motion event of its own warp, exactly as
    # for the main window, so there may be no event at all; if there is one, it must be right.
    p=rec('P2'); check('no wrong event for a move inside the focused window (like the main window)', p and (p[5]==0 or (p[:3]==[A,150,75] and p[3]==0 and p[4]==0)), p)
    focus(main); ack(3)
    check('mw9 step 4', waitstate(4))
    check('_MOUSEMOVE 30,40 (main window, focused): pointer at main + (30,40)', pointer()==at(main,30,40), (pointer(),at(main,30,40)))
    p=rec('P3'); check('reported as (30,40) in the main window', p and p[:3]==[D,30,40], p)
    focus(a); ack(4)
    check('mw9 step 5', waitstate(5))
    check('_MOUSEMOVE 60,70 into the main window while A has the focus', pointer()==at(main,60,70), (pointer(),at(main,60,70)))
    p=rec('P4'); check('reported as (60,70) in the main window', p and p[:3]==[D,60,70], p)
    before=pointer(); focus(other); ack(5)
    check('mw9 step 6', waitstate(6))
    check('another program has the focus: _MOUSEMOVE does nothing (as before)', pointer()==before, (pointer(),before))
    focus(main); ack(6)
    check('mw9 step 7', waitstate(7))
    check('no handle: _MOUSEMOVE uses the main window even with _DEST bound to A', pointer()==at(main,25,35), (pointer(),at(main,25,35)))
    check('outside the image = error 5, not a screen handle = error 258', rec('E1')==[5] and rec('E2')==[5] and rec('E3')==[258], (rec('E1'),rec('E2'),rec('E3')))
    ack(7)
    check('mw9 finished', waitstate(8))
finally:
    try: prog.kill()
    except: pass
    wm.kill(); xv.kill()
print('RESULT',sum(res),'/',len(res))
