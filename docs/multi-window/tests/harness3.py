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
prog=subprocess.Popen(['./mw3'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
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
X.XResizeWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_uint,ctypes.c_uint]
def resize(w,h,nw,nh):
    for (win,x,y,ww,hh) in windows():
        if ww==w and hh==h:
            X.XResizeWindow(dpy,win,nw,nh); X.XFlush(dpy); return True
    return False
res=[]
def check(name,cond): res.append((name,cond)); print(('PASS ' if cond else 'FAIL ')+name, flush=True)
try:
    assert waitstate(1); im=shot('u1.png'); print('u1',px(im,5,5),px(im,130,100))
    check('array: c on top (yellow)',px(im,5,5)==(255,255,0)); check('array: b next (not green/red at 130,100)',px(im,130,100) not in [(0,255,0),(255,0,0),(255,255,0)]); ack(1)
    assert waitstate(2); im=shot('u2.png'); check('layer 10: a on top (green)',px(im,5,5)==(0,255,0)); ack(2)
    time.sleep(0.3); click(300,200); time.sleep(0.5); key('k'); time.sleep(0.3)
    assert waitstate(3); im=shot('u3.png'); print('u3',px(im,5,5),px(im,300,200)); check('click on lower layer: a stays on top',px(im,5,5)==(0,255,0)); ack(3)
    assert waitstate(4); im=shot('u4.png'); check('a to layer 200: main covers (red)',px(im,5,5)==(255,0,0)); ack(4)
    assert waitstate(6); time.sleep(0.3); check('resize c',resize(120,90,240,180)); time.sleep(0.6); move(130,95); time.sleep(0.2); move(120,90); time.sleep(0.5)
    im=shot('u6.png'); print('u6',px(im,230,170)); check('c stretched to 240x180 (yellow at 230,170)',px(im,230,170)==(255,255,0)); ack(6)
    assert waitstate(7); ack(7)
    prog.wait(timeout=20)
except Exception as e:
    print('HARNESS ERROR',repr(e))
finally:
    if prog.poll() is None: prog.kill()
    xv.kill()
L=open('log.txt').read() if os.path.exists('log.txt') else ''
for exp in ['1 array top=c -1','2 zeros main to top -1','2 default layer  128  128','2 layer a=10 top=a -1  layer  10','3 after click main: top=a -1  key=k',
            '4 a to layer 200 top=main -1','5 style c= 9','5 opacity c= 128','5 main style has ontop -1','5 main opacity= 200',
            '5 resize off/on c= 1  9','6 sizeable ok -1  style= 8  opacity= 255','6 bad option err= 5','6 consts 32  64  128  256  style err= 5','7 stretched mouse  60  45  screen=c -1']:
    check('log: '+exp, exp in L.splitlines() or exp+' ' in L.splitlines())
check('log: 6 flags newscreen', any(l.startswith('6 flags newscreen ok -1  style=') and l.rstrip().endswith('opacity= 200  top still main -1') for l in L.splitlines()))
print(L if L else 'no log')
print('prog.err:',open('prog.err').read()[-800:])
