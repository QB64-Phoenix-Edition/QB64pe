# harness7.py: _SCREENMOVE _MIDDLE of extra windows (mw7.bas) under fakewm. Usage: python3 harness7.py [./mw7]
import ctypes, subprocess, time, os, sys
D=':92'; HERE=os.path.dirname(os.path.abspath(__file__)); PROG=sys.argv[1] if len(sys.argv)>1 else './mw7'
X=ctypes.CDLL('libX11.so.6')
X.XOpenDisplay.restype=ctypes.c_void_p; X.XOpenDisplay.argtypes=[ctypes.c_char_p]
X.XDefaultRootWindow.restype=ctypes.c_ulong; X.XDefaultRootWindow.argtypes=[ctypes.c_void_p]
X.XQueryTree.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),ctypes.POINTER(ctypes.c_uint)]
X.XGetGeometry.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.POINTER(ctypes.c_ulong)]+[ctypes.POINTER(ctypes.c_int)]*2+[ctypes.POINTER(ctypes.c_uint)]*4
X.XTranslateCoordinates.argtypes=[ctypes.c_void_p,ctypes.c_ulong,ctypes.c_ulong,ctypes.c_int,ctypes.c_int,ctypes.POINTER(ctypes.c_int),ctypes.POINTER(ctypes.c_int),ctypes.POINTER(ctypes.c_ulong)]
for f in ('state.txt','ack.txt','pos.txt'):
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
res=[]
def check(name,got,exp): ok=got==exp; res.append(ok); print(('PASS ' if ok else 'FAIL ')+f'{name}: got {got}, expected {exp}',flush=True)
prog=subprocess.Popen([PROG],env=env)
try:
    waitstate(1); C=clients(); print('framed windows (size: client origin):',C)
    check('main window _MIDDLE (upstream)', C.get((400,300)), expect(400,300))
    check('extra window _MIDDLE right after _NEWSCREEN', C.get((200,100)), expect(200,100))
    open('ack.txt','w').write('1\n'); waitstate(2); C=clients(); print('framed windows:',C)
    check('extra window _MIDDLE right after _SCREENSURFACE (new size)', C.get((300,200)), expect(300,200))
    open('ack.txt','w').write('2\n'); waitstate(3); time.sleep(0.3); C=clients(); print('framed windows:',C)
    check('explicit _SCREENMOVE after _MIDDLE wins', C.get((260,120)), (50,100))
    open('ack.txt','w').write('3\n')
    check('_SCREENX/_SCREENY after the explicit move', tuple(int(v) for v in open('pos.txt').read().split()), (50,100))
finally:
    prog.kill(); wm.kill(); xv.kill()
print('RESULT',sum(res),'/',len(res))
