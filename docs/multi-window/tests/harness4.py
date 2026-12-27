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
prog=subprocess.Popen(['./cubes3'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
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
X.XMoveWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int,ctypes.c_int]
def ours():
    return sorted([w for w in windows() if w[3]==512 and w[4]==384], key=lambda w:w[1])
res=[]
def check(name,cond): res.append((name,cond)); print(('PASS ' if cond else 'FAIL ')+name, flush=True)
try:
    time.sleep(3); w=ours(); print('start',[(x,y) for (_,x,y,_,_) in w])
    check('3 windows', len(w)==3)
    xs=[x for (_,x,y,_,_) in w]; ys=[y for (_,x,y,_,_) in w]
    check('side by side + staggered', xs==[60,588,1116] and ys==[60,100,140])
    key(' '); time.sleep(1.0)
    im=shot('c1.png'); bg=(16,20,40)
    crops=[im.crop((x,y,x+512,y+384)) for (_,x,y,_,_) in w]
    from PIL import ImageChops
    for i in (1,2):
        d=ImageChops.difference(crops[0].convert('RGB'),crops[i].convert('RGB')); print('diff bbox',i,d.getbbox(), max(d.getextrema(), key=lambda e:e[1]))
    key(' ')
    cent=[px(im,x+256,y+192) for (_,x,y,_,_) in w]; print('centres',cent)
    check('cube drawn in all 3 (centre not background)', all(c!=bg for c in cent))
    check('all 3 show the same frame', cent[0]==cent[1]==cent[2])
    key('o'); time.sleep(0.4); im2=shot('c2.png'); check('cube rotates', px(im2,60+100,60+80)!=px(im,60+100,60+80) or px(im2,60+220,60+150)!=px(im,60+220,60+150))
    # "drag" window 2 to 300,300 -> others follow
    X.XMoveWindow(dpy,w[1][0],300,300); X.XFlush(dpy); time.sleep(1.0)
    w2=ours(); print('after move 2',[(x,y) for (_,x,y,_,_) in w2])
    check('snap: others follow window 2', [(x,y) for (_,x,y,_,_) in w2]==[(-228,260),(300,300),(828,340)])
    # turn snap off, move window 3, others stay
    key('s'); time.sleep(0.5)
    X.XMoveWindow(dpy,w2[2][0],700,500); X.XFlush(dpy); time.sleep(1.0)
    w3=ours(); print('snap off move 3',[(x,y) for (_,x,y,_,_) in w3])
    check('snap off: others stay', (w3[0][1],w3[0][2])==(-228,260) and (w3[1][1],w3[1][2])==(300,300))
    key('s'); time.sleep(1.0); w4=ours(); print('snap on again',[(x,y) for (_,x,y,_,_) in w4])
    check('snap on again re-arranges from window 1', [(x,y) for (_,x,y,_,_) in w4]==[(-228,260),(300,300),(828,340)])
    # close box of window 3: the program frees it (_EXIT(handle) + _FREESCREEN), the others keep running
    ev=XEvent(); ev.xclient.type=33; ev.xclient.window=w4[2][0]; ev.xclient.message_type=X.XInternAtom(dpy,b'WM_PROTOCOLS',0)
    ev.xclient.format=32; ev.xclient.l[0]=X.XInternAtom(dpy,b'WM_DELETE_WINDOW',0)
    X.XSendEvent(dpy,w4[2][0],0,0,ctypes.byref(ev)); X.XFlush(dpy); time.sleep(1.0)
    w5=ours(); print('after close box of 3',[(x,y) for (_,x,y,_,_) in w5])
    check('close box of window 3: freed by the program, windows 1 and 2 stay', [(x,y) for (_,x,y,_,_) in w5]==[(-228,260),(300,300)] and prog.poll() is None)
    im3=shot('c3.png'); im4=shot('c4.png')
    check('the remaining windows keep animating', px(im3,300+256,300+192)!=px(im4,300+256,300+192) or px(im3,300+200,300+150)!=px(im4,300+200,300+150))
    move(600,400); time.sleep(0.2)
    T.XTestFakeKeyEvent(dpy,X.XKeysymToKeycode(dpy,0xff1b),1,0); T.XTestFakeKeyEvent(dpy,X.XKeysymToKeycode(dpy,0xff1b),0,0); X.XFlush(dpy)
    prog.wait(timeout=20)
except Exception as e:
    print('HARNESS ERROR',repr(e))
finally:
    if prog.poll() is None: prog.kill()
    xv.kill()
print(open('log.txt').read() if os.path.exists('log.txt') else 'no log')
print('prog.err:',open('prog.err').read()[-800:])
