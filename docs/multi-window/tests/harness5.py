import ctypes, ctypes.util, os, subprocess, sys, time
from PIL import Image
D=':99'
X=ctypes.CDLL('libX11.so.6'); T=ctypes.CDLL('libXtst.so.6')
X.XOpenDisplay.restype=ctypes.c_void_p; X.XOpenDisplay.argtypes=[ctypes.c_char_p]
X.XDefaultRootWindow.restype=ctypes.c_ulong; X.XDefaultRootWindow.argtypes=[ctypes.c_void_p]
X.XFlush.argtypes=[ctypes.c_void_p]; X.XSync.argtypes=[ctypes.c_void_p,ctypes.c_int]
X.XKeysymToKeycode.argtypes=[ctypes.c_void_p,ctypes.c_ulong]; X.XKeysymToKeycode.restype=ctypes.c_ubyte
T.XTestFakeMotionEvent.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_int,ctypes.c_int,ctypes.c_ulong]
T.XTestFakeButtonEvent.argtypes=[ctypes.c_void_p,ctypes.c_uint,ctypes.c_int,ctypes.c_ulong]
T.XTestFakeKeyEvent.argtypes=[ctypes.c_void_p,ctypes.c_uint,ctypes.c_int,ctypes.c_ulong]
X.XQueryTree.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),ctypes.POINTER(ctypes.c_uint)]
X.XGetGeometry.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(ctypes.c_ulong)]+[ctypes.POINTER(ctypes.c_int)]*2+[ctypes.POINTER(ctypes.c_uint)]*4
X.XInternAtom.argtypes=[ctypes.c_void_p,ctypes.c_char_p,ctypes.c_int]; X.XInternAtom.restype=ctypes.c_ulong
X.XGetWindowAttributes.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_void_p]
class XClientMessageEvent(ctypes.Structure):
    _fields_=[('type',ctypes.c_int),('serial',ctypes.c_ulong),('send_event',ctypes.c_int),('display',ctypes.c_void_p),('window',ctypes.c_ulong),('message_type',ctypes.c_ulong),('format',ctypes.c_int),('l',ctypes.c_long*5)]
class XEvent(ctypes.Union):
    _fields_=[('xclient',XClientMessageEvent),('pad',ctypes.c_long*24)]
X.XSendEvent.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int,ctypes.c_long,ctypes.POINTER(XEvent)]

xv=subprocess.Popen(['Xvfb',D,'-screen','0','2000x1000x24','-nolisten','tcp'],stderr=subprocess.DEVNULL)
time.sleep(1.5)
dpy=X.XOpenDisplay(D.encode()); root=X.XDefaultRootWindow(dpy)
for f in ('state.txt','ack.txt','log.txt'):
    if os.path.exists(f): os.remove(f)
env=dict(os.environ,DISPLAY=D,LD_LIBRARY_PATH=os.environ.get('LD_LIBRARY_PATH',''))
prog=subprocess.Popen(['./mw5'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
def state():
    try: return int(open('state.txt').read().split()[0])
    except: return -1
def waitstate(n,to=30):
    t=time.time()
    while time.time()-t<to:
        if state()==n: return True
        if prog.poll() is not None: return False
        time.sleep(0.05)
    return False
def ack(n): open('ack.tmp','w').write(str(n)+'\n'); os.replace('ack.tmp','ack.txt')
def move(x,y): T.XTestFakeMotionEvent(dpy,-1,x,y,0); X.XFlush(dpy)
def windows():
    r=ctypes.c_ulong(); p=ctypes.c_ulong(); ch=ctypes.POINTER(ctypes.c_ulong)(); n=ctypes.c_uint()
    X.XQueryTree(dpy,root,ctypes.byref(r),ctypes.byref(p),ctypes.byref(ch),ctypes.byref(n))
    out=[]
    for i in range(n.value):
        w=ch[i]; rr=ctypes.c_ulong(); x=ctypes.c_int(); y=ctypes.c_int(); ww=ctypes.c_uint(); hh=ctypes.c_uint(); b=ctypes.c_uint(); d=ctypes.c_uint()
        X.XGetGeometry(dpy,w,ctypes.byref(rr),ctypes.byref(x),ctypes.byref(y),ctypes.byref(ww),ctypes.byref(hh),ctypes.byref(b),ctypes.byref(d))
        out.append((w,x.value,y.value,ww.value,hh.value))
    return out
X.XResizeWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_uint,ctypes.c_uint]
res=[]
def check(name,cond): res.append((name,cond)); print(('PASS ' if cond else 'FAIL ')+name, flush=True)
import re
def log():
    # 'D-10 -2' -> ['D','-10','-2'] (QB64 prints a negative number without a space before it)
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
try:
    ok=waitstate(1,20); check('mw5 reached resize step', ok)
    L=log(); D,H=rec('D')
    check('screen handles: main 0, extra -16777217', D==0 and H==-16777217)
    check('_SCREENSURFACE: screen now shows a 320x100 image, _DEST = window', rec('W')==[320,100,-1])
    check('_SOURCE screenHandle reads the new image; _SOURCE reports the window; _DEST followed the window', rec('P')==[-1,-1,-1,-1])
    check('_SCREENSURFACE(h) = new image, old image unchanged', rec('S')==[-1,200,150])
    check('freeing the old image keeps the window', rec('M')==[-1])
    ew=[w for w in windows() if w[3]==320 and w[4]==100]
    check('_SCREENSURFACE resizes the window to match', len(ew)==1)
    check('own resize is not a _RESIZE event; size reported', rec('R')==[0,320,100])
    check('errors: text image, not a screen, main image, image of another screen, unused handle, _DISPLAY as screen',
          [rec(t) for t in ('E1','E2','E3','E4','E5','E6')]==[[5],[258],[5],[5],[258],[258]])
    check('_FREESCREEN of the _DEST window: _DEST back to page 0', rec('F')==[-1,-1])
    check('_RESIZE(0) = _RESIZE (main window)', rec('N')==[0,0])
    check('_SCREENSURFACE 0, img = SCREEN img', rec('Z')==[-1,-1])
    if ew:
        X.XResizeWindow(dpy,ew[0][0],260,180); X.XFlush(dpy)
    ack(1)
    ok=waitstate(2,20); check('mw5 reached mouse step', ok)
    check('user resize: _RESIZE(h) true, new size, new image via _SCREENSURFACE', rec('U')==[-1,260,180,260,180])
    check('no second event, window keeps user size', rec('V')==[0,260,180])
    ew=[w for w in windows() if w[3]==260 and w[4]==180]
    check('window still 260x180', len(ew)==1)
    ex,ey=(ew[0][1],ew[0][2]) if ew else (400,0)
    time.sleep(0.3)
    for (x,y) in [(50,50),(60,55),(70,60)]: move(x,y); time.sleep(0.15)
    for (x,y) in [(ex+20,ey+30),(ex+30,ey+35),(ex+40,ey+40)]: move(x,y); time.sleep(0.15)
    move(80,70); time.sleep(0.15)
    # click the main window (it gets the focus), then drag in the extra window: the focus moves
    # between two program windows, which must not release the held button
    T.XTestFakeButtonEvent(dpy,1,1,0); T.XTestFakeButtonEvent(dpy,1,0,0); X.XFlush(dpy); time.sleep(0.3)
    move(ex+100,ey+100); time.sleep(0.15)
    T.XTestFakeButtonEvent(dpy,1,1,0); X.XFlush(dpy); time.sleep(0.15)
    for i in range(1,6): move(ex+100+i*10,ey+100); time.sleep(0.1)
    T.XTestFakeButtonEvent(dpy,1,0,0); X.XFlush(dpy); time.sleep(0.15)
    ack(2)
    ok=waitstate(3,20); check('mw5 finished', ok)
    Q=[[int(float(v)) for v in l[1:]] for l in log() if l and l[0]=='Q']
    print('events',Q)
    mainev=[q for q in Q if q[0]==D]; extra=[q for q in Q if q[0]==H]
    check('main window queue: its own events', any(q[1]==60 and q[2]==55 for q in mainev))
    check('extra window queue (_MOUSEINPUT(h&)): image coords', any(q[1]==30 and q[2]==35 for q in extra))
    check('main window queue has no extra-window positions', not any(q[1]==30 and q[2]==35 for q in mainev))
    check('every event is from one of the two windows', len(Q)>0 and all(q[0] in (D,H) for q in Q))
    check('no movement jump when crossing windows', all(abs(q[3])<=20 and abs(q[4])<=20 for q in Q))
    drag=[q for q in Q if q[0]==H and q[2]==100 and 110<=q[1]<=140]
    check('drag after a focus change keeps the button held', len(drag)>=4 and all(q[5]==-1 for q in drag))
finally:
    try: prog.kill()
    except: pass
    xv.kill()
print('RESULT', sum(1 for _,c in res if c),'/',len(res))
