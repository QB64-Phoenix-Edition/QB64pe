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

xv=subprocess.Popen(['Xvfb',D,'-screen','0','800x600x24','-nolisten','tcp'],stderr=subprocess.DEVNULL)
time.sleep(1.5)
dpy=X.XOpenDisplay(D.encode()); root=X.XDefaultRootWindow(dpy)
for f in ('state.txt','ack.txt','log.txt'):
    if os.path.exists(f): os.remove(f)
env=dict(os.environ,DISPLAY=D,LD_LIBRARY_PATH=os.environ.get('LD_LIBRARY_PATH',''))
prog=subprocess.Popen(['./mw10'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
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
def shot(name):
    time.sleep(0.4)
    subprocess.run(['import','-display',D,'-window','root',name],check=False)
    return Image.open(name).convert('RGB')
def move(x,y): T.XTestFakeMotionEvent(dpy,-1,x,y,0); X.XFlush(dpy)
def click(x,y): move(x,y); time.sleep(0.1); T.XTestFakeButtonEvent(dpy,1,1,0); T.XTestFakeButtonEvent(dpy,1,0,0); X.XFlush(dpy)
def key(ch):
    kc=X.XKeysymToKeycode(dpy,ord(ch)); T.XTestFakeKeyEvent(dpy,kc,1,0); T.XTestFakeKeyEvent(dpy,kc,0,0); X.XFlush(dpy)
def windows():
    r=ctypes.c_ulong(); p=ctypes.c_ulong(); ch=ctypes.POINTER(ctypes.c_ulong)(); n=ctypes.c_uint()
    X.XQueryTree(dpy,root,ctypes.byref(r),ctypes.byref(p),ctypes.byref(ch),ctypes.byref(n))
    out=[]
    for i in range(n.value):
        w=ch[i]; rr=ctypes.c_ulong(); x=ctypes.c_int(); y=ctypes.c_int(); ww=ctypes.c_uint(); hh=ctypes.c_uint(); b=ctypes.c_uint(); d=ctypes.c_uint()
        X.XGetGeometry(dpy,w,ctypes.byref(rr),ctypes.byref(x),ctypes.byref(y),ctypes.byref(ww),ctypes.byref(hh),ctypes.byref(b),ctypes.byref(d))
        out.append((w,x.value,y.value,ww.value,hh.value))
    return out
def close_window(w,h):
    for (win,x,y,ww,hh) in windows():
        if ww==w and hh==h:
            ev=XEvent(); ev.xclient.type=33; ev.xclient.window=win; ev.xclient.message_type=X.XInternAtom(dpy,b'WM_PROTOCOLS',0)
            ev.xclient.format=32; ev.xclient.l[0]=X.XInternAtom(dpy,b'WM_DELETE_WINDOW',0)
            X.XSendEvent(dpy,win,0,0,ctypes.byref(ev)); X.XFlush(dpy); return True
    return False
def px(img,x,y): return img.getpixel((x,y))
res=[]
def check(name,cond): res.append((name,cond)); print(('PASS ' if cond else 'FAIL ')+name, flush=True)
def kdown(ch): T.XTestFakeKeyEvent(dpy,X.XKeysymToKeycode(dpy,ord(ch)),1,0); X.XFlush(dpy)
def kup(ch): T.XTestFakeKeyEvent(dpy,X.XKeysymToKeycode(dpy,ord(ch)),0,0); X.XFlush(dpy)
try:
    assert waitstate(1); click(100,100); time.sleep(0.3); key('1'); time.sleep(0.3); ack(1)
    assert waitstate(2); click(500,75); time.sleep(0.3); key('2'); time.sleep(0.3); ack(2)
    assert waitstate(3); kdown('z'); time.sleep(0.3); ack(3)
    assert waitstate(4); kup('z'); time.sleep(0.2); key('3'); time.sleep(0.3); ack(4)
    assert waitstate(5); ack(5); time.sleep(0.5); key('h'); key('i'); time.sleep(0.1)
    kc=X.XKeysymToKeycode(dpy,0xff0d); T.XTestFakeKeyEvent(dpy,kc,1,0); T.XTestFakeKeyEvent(dpy,kc,0,0); X.XFlush(dpy)
    assert waitstate(51); ack(51); time.sleep(0.6); key('s'); time.sleep(0.2)
    assert waitstate(6); kdown('q'); time.sleep(0.3); ack(6)
    assert waitstate(7); click(100,100); time.sleep(0.4); kup('q'); time.sleep(0.2); ack(7)
    assert waitstate(8); ack(8)
    prog.wait(timeout=20)
except Exception as e:
    print('HARNESS ERROR',repr(e))
finally:
    if prog.poll() is None: prog.kill()
    xv.kill()
L=open('log.txt').read() if os.path.exists('log.txt') else ''
print(L)
for exp,name in [('K1 a=[2] main=[1]','each window keeps its own keys: INKEY$ (main) and INKEY$(a&)'),
                 ('K2 main= 0  by handle a,main=-1  0','_KEYDOWN without a handle = main window; _KEYDOWN(k, h) reads that window'),
                 ('C a had keys -1  after _KEYCLEAR ,a=[]','_KEYCLEAR , h& empties that window'),
                 ('I line input from a=[hi] main inkey=[]','LINE INPUT reads the window _SOURCE is bound to'),
                 ('Z sleep woke by a key in a -1  key=[s]','SLEEP wakes up on a key in an extra window'),
                 ('K6 q in a while focused=-1  after the focus moved= 0','_KEYDOWN(k, h&) is true only while h& has the focus'),
                 ('W focus main,a,any=-1  0 -1','_WINDOWHASFOCUS(h)'),
                 ('K5 focus of freed err= 258','_WINDOWHASFOCUS of a freed screen = error 258'),
                 ('E1 258','INKEY$ of a freed screen = error 258'),('E2 258','_KEYCLEAR of a freed screen = error 258'),
                 ('E3 258','_KEYHIT of a freed screen = error 258'),('E4 258','_KEYDOWN with a number that is not a screen = error 258'),
                 ('E5 258','_WINDOWHASFOCUS with a number that is not a screen = error 258')]:
    check(name+' ('+exp+')', exp in L.splitlines() or exp+' ' in L.splitlines())
import re
# (holding z down makes the X server repeat it: any number of z presses)
check('_KEYHIT(h) reads that screen without changing the key source', re.search(r'^K3 a hits=\[( 122)+-122 51-51\] main hit= 0  main inkey=\[\]', L, re.M) is not None)
print('RESULT', sum(1 for _,c in res if c),'/',len(res))
