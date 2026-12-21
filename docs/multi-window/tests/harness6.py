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
prog=subprocess.Popen(['./mw6'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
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
class XClientMessageEvent(ctypes.Structure):
    _fields_=[('type',ctypes.c_int),('serial',ctypes.c_ulong),('send_event',ctypes.c_int),('display',ctypes.c_void_p),('window',ctypes.c_ulong),('message_type',ctypes.c_ulong),('format',ctypes.c_int),('l',ctypes.c_long*5)]
class XEvent(ctypes.Union):
    _fields_=[('xclient',XClientMessageEvent),('pad',ctypes.c_long*24)]
X.XSendEvent.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int,ctypes.c_long,ctypes.POINTER(XEvent)]
X.XInternAtom.restype=ctypes.c_ulong; X.XInternAtom.argtypes=[ctypes.c_void_p,ctypes.c_char_p,ctypes.c_int]
def close_window(w,h):
    for (win,x,y,ww,hh) in windows():
        if ww==w and hh==h:
            ev=XEvent(); ev.xclient.type=33; ev.xclient.window=win; ev.xclient.message_type=X.XInternAtom(dpy,b'WM_PROTOCOLS',0)
            ev.xclient.format=32; ev.xclient.l[0]=X.XInternAtom(dpy,b'WM_DELETE_WINDOW',0)
            X.XSendEvent(dpy,win,0,0,ctypes.byref(ev)); X.XFlush(dpy); return True
    return False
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
    check('mw6: no close request yet', waitstate(1,20) and rec('X0')==[0])
    close_window(200,150); close_window(160,120); time.sleep(0.6); ack(1)
    ok=waitstate(2,20)
    check('A close box: _EXIT(a)=1 once, A and B stay open, no plain _EXIT', rec('X1')==[1,0,-1,-1,0])
    check('B close box reported by _EXIT(b)', rec('E1')==[1,0])
    check('not a screen handle (positive number, image handle) = error 258', rec('E2')==[258] and rec('E3')==[0,258])
    close_window(300,200); close_window(200,150); time.sleep(0.6); ack(2)
    ok=waitstate(3,20)
    check('main close box of a program that uses _EXIT: _EXIT(0)=1, main stays open; A again 1; plain _EXIT read by _EXIT(0)', rec('X2')==[1,-1,1,0])
    close_window(160,120); time.sleep(0.6); ack(3)
    ok=waitstate(6,20)
    check('_FREESCREEN 0 = error 5; freed A returns 0; B reports its click', ok and rec('X3')==[1,0,0,5,-1])
    # a program without _EXIT: the main window's close box ends it, even while another window is open
    prog.wait(timeout=10)
    for f in ('state.txt','ack.txt'):
        if os.path.exists(f): os.remove(f)
    prog=subprocess.Popen(['./mw6b'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
    ok=waitstate(1,20); time.sleep(0.6)
    two=len([w for w in windows() if (w[3],w[4]) in ((300,200),(200,150))])==2
    close_window(200,150); time.sleep(0.6)
    check('no _EXIT in the program: an extra window close box keeps it open and running',
          prog.poll() is None and len([w for w in windows() if (w[3],w[4])==(200,150)])==1)
    close_window(300,200)
    try: prog.wait(timeout=5); ended=True
    except Exception: ended=False
    check('no _EXIT in the program: main close box ends it although another window is open', ok and two and ended)
finally:
    try: prog.kill()
    except: pass
    xv.kill()
print('RESULT', sum(1 for _,c in res if c),'/',len(res))
