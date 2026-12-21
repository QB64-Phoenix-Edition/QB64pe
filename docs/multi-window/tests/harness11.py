# harness11.py: mw11.bas (per-window display, image keywords with screen handles, full screen, size limits, ...)
import ctypes, ctypes.util, os, subprocess, sys, time
from PIL import Image
D=':95'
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
prog=subprocess.Popen(['./mw11'],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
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
def check(name,cond,info=''): res.append((name,cond)); print(('PASS ' if cond else 'FAIL ')+name+(('  '+str(info)) if not cond else ''), flush=True)
def kdown(ks): T.XTestFakeKeyEvent(dpy,X.XKeysymToKeycode(dpy,ks),1,0); X.XFlush(dpy)
def kup(ks): T.XTestFakeKeyEvent(dpy,X.XKeysymToKeycode(dpy,ks),0,0); X.XFlush(dpy)
def altenter():
    kdown(0xffe9); kdown(0xff0d); time.sleep(0.05); kup(0xff0d); kup(0xffe9)
import re
def log():
    try: lines=open('log.txt').read().splitlines()
    except: return []
    return lines
def line(tag):
    for l in log():
        if l.startswith(tag+' '): return l.rstrip()
    return None
X.XSetInputFocus.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_int,ctypes.c_ulong]
X.XResizeWindow.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_uint,ctypes.c_uint]
class XSizeHints(ctypes.Structure):
    _fields_=[('flags',ctypes.c_long)]+[(n,ctypes.c_int) for n in ('x','y','width','height','min_width','min_height','max_width','max_height',
              'width_inc','height_inc','min_ax','min_ay','max_ax','max_ay','base_width','base_height','win_gravity')]
X.XGetWMNormalHints.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(XSizeHints),ctypes.POINTER(ctypes.c_long)]
def hints(w):
    sh=XSizeHints(); sup=ctypes.c_long()
    X.XGetWMNormalHints(dpy,w,ctypes.byref(sh),ctypes.byref(sup))
    return [sh.flags,sh.x,sh.y,sh.width,sh.height,sh.min_width,sh.min_height,sh.max_width,sh.max_height]
def find(w,h):
    for (win,x,y,ww,hh) in windows():
        if ww==w and hh==h: return (win,x,y)
    return None
try:
    assert waitstate(1); im=shot('m1.png')
    check('_DISPLAY a&: A keeps the shown frame (blue), main updates by itself (yellow)', px(im,450,50)==(0,0,255) and px(im,100,100)==(255,255,0), (px(im,450,50),px(im,100,100)))
    ack(1)
    assert waitstate(2); im=shot('m2.png'); check('_AUTODISPLAY a&: A updates again (green)', px(im,450,50)==(0,255,0), px(im,450,50)); ack(2)
    assert waitstate(3); im=shot('m3.png')
    check('plain _DISPLAY: the main window stops (still yellow), A goes on (cyan)', px(im,100,100)==(255,255,0) and px(im,450,50)==(0,255,255), (px(im,100,100),px(im,450,50)))
    ack(3)
    assert waitstate(5); im=shot('m5.png'); w=find(800,600)
    check('_FULLSCREEN _STRETCH, , a&: A covers the desktop', w is not None, windows())
    check('_STRETCH keeps the shape: black bars above and below, image in the middle', px(im,400,50)==(0,0,0) and px(im,400,300)==(0,0,255) and px(im,400,560)==(0,0,0), (px(im,400,50),px(im,400,300),px(im,400,560)))
    ack(5)
    assert waitstate(6); im=shot('m6.png')
    check('_SQUAREPIXELS: 2x (600x200, centred)', px(im,90,300)==(0,0,0) and px(im,110,300)==(0,0,255) and px(im,400,195)==(0,0,0) and px(im,400,205)==(0,0,255), (px(im,90,300),px(im,110,300),px(im,400,195),px(im,400,205)))
    ack(6)
    assert waitstate(7); w=find(300,100); check('_FULLSCREEN _OFF: A back to 300x100 at 400,0', w is not None and w[1:]==(400,0), windows()); ack(7)
    assert waitstate(8); w=find(300,100)
    hn=hints(w[0]) if w else []
    check('_WINDOWSIZELIMIT (100,50)-(600,300), a&: size hints', hn[5:9]==[100,50,600,300], hn[:9])
    L=line('R1'); check('_WINDOWHANDLE(0, a&) = the X11 window of A; _RESIZE ON sets _SIZEABLE', L is not None and w is not None and L==('R1 sizeable=-1  handle= %d' % w[0]), (L, w and w[0]))
    X.XResizeWindow(dpy,w[0],600,200); X.XFlush(dpy); time.sleep(0.8); im=shot('m8.png')
    c=px(im,400+301,101)
    check('_RESIZE ON, _SMOOTH, a&: the stretched checkerboard is smoothed (grey)', 40<c[0]<215 and c[0]==c[1]==c[2], c)
    X.XResizeWindow(dpy,w[0],300,100); X.XFlush(dpy); time.sleep(0.3)
    ack(8)
    assert waitstate(9); click(450,50); time.sleep(0.3); key('o'); key('k'); time.sleep(0.3); ack(9)
    assert waitstate(10); time.sleep(0.2); altenter(); time.sleep(0.5); ack(10)
    assert waitstate(11); time.sleep(0.6); im=shot('m11.png'); w=find(800,600)
    if w: X.XSetInputFocus(dpy,w[0],1,0); X.XSync(dpy,0); time.sleep(0.3) # no window manager: give A the focus by hand
    altenter(); time.sleep(0.4); ack(11)
    assert waitstate(12)
    XD=os.path.join(os.path.dirname(os.path.abspath(__file__)),'xdndsend')
    if not os.path.exists(XD) or os.path.getmtime(XD) < os.path.getmtime(XD+'.c'):
        subprocess.run(['gcc','-O2','-o',XD,XD+'.c','-lX11'],check=True)
    wa=find(300,100); wm_=find(300,200)
    ra=subprocess.run([XD,str(wa[0]),'450','50','file:///tmp/one.txt\r\n'],env=env,capture_output=True,text=True).stdout.strip()
    rm=subprocess.run([XD,str(wm_[0]),'100','100','file:///tmp/two.txt\r\n'],env=env,capture_output=True,text=True).stdout.strip()
    print('xdnd',ra,rm)
    ack(12)
    assert waitstate(13)
    prog.wait(timeout=20)
except Exception as e:
    print('HARNESS ERROR',repr(e))
finally:
    if prog.poll() is None: prog.kill()
    xv.kill()
L=open('log.txt').read() if os.path.exists('log.txt') else ''
print(L)
for exp,name in [('F0 nofocus a= 0  auto=-1 -1  display(a)=img -1','NOFOCUS; _AUTODISPLAY(h&) on by default; _DISPLAY(h&) = its image'),
                 ('D1 auto a,main= 0 -1','_DISPLAY a& turns only A\'s _AUTODISPLAY off'),('D2 auto a,main=-1  0','plain _DISPLAY turns only the main window\'s off'),
                 ('I1 putimage=-1  copy w,h= 300  100  pixelsize= 4','_PUTIMAGE, _PRINTSTRING, _COPYIMAGE, _PIXELSIZE with a screen handle'),
                 ('I2 saved -1','_SAVEIMAGE with a screen handle'),('I3 mem size= 120000','_MEMIMAGE with a screen handle'),
                 ('I4 clearcolor=-1','_CLEARCOLOR with a screen handle'),('I5 font= 8  main font= 16','_FONT with a screen handle'),
                 ('I6 palette=-1','_PALETTECOLOR with a screen handle'),('I7 copypalette=-1','_COPYPALETTE with a screen handle'),
                 ('I8 maptriangle=-1  setalpha= 128','_MAPTRIANGLE, PCOPY, _SETALPHA with a screen handle'),
                 ('I9 freed errors= 258  258  258  258','image keywords with a freed screen handle = error 258'),
                 ('S1 full= 1  0  scaled= 800  600  smooth= 0','_FULLSCREEN(a&), _SCALEDWIDTH/HEIGHT(a&), _SMOOTH(a&)'),
                 ('S2 full= 2  smooth=-1','_FULLSCREEN _SQUAREPIXELS, _SMOOTH, a&'),
                 ('S3 full= 0  back at  400  0  resize event= 0','_FULLSCREEN _OFF, , a&: no _RESIZE event'),
                 ('R2 sizeable= 0','_RESIZE OFF, , a&'),
                 ('K1 input$ from a=[ok] main=[]','INPUT$ reads the window _SOURCE is bound to'),
                 ('K2 alt+enter full= 1','Alt+Enter in an extra window toggles its full screen mode'),
                 ('K3 after _ALLOWFULLSCREEN _OFF full= 1','_ALLOWFULLSCREEN _OFF, , a&: Alt+Enter no longer changes it'),
                 ('K4 default mode= 1  off= 0','_FULLSCREEN , , a& = _STRETCH'),
                 ('G1 filedrop a,main=-1  0  files a,main= 1  0  name=[/tmp/one.txt] after finish= 0  off= 0  err= 0','file drops per window (_ACCEPTFILEDROP, _TOTALDROPPEDFILES, _DROPPEDFILE$, _FINISHDROP with a handle); _DISPLAYORDER takes one'),
                 ('E1 errors= 258  258  258','window keywords with a number that is not a screen handle = error 258')]:
    check(name+' ('+exp+')', exp in L.splitlines() or exp+' ' in L.splitlines())
print('RESULT', sum(1 for _,c in res if c),'/',len(res))
