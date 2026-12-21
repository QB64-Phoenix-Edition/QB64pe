# harness8.py: _SCREENICON [h&], _ICON and the mouse pointer per window (mw8.bas) under fakewm.
# Usage: python3 harness8.py [./mw8]
import ctypes, subprocess, time, os, sys
D=':90'; HERE=os.path.dirname(os.path.abspath(__file__)); PROG=sys.argv[1] if len(sys.argv)>1 else './mw8'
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
SIZES={'main':(300,200),'a':(200,150),'b':(160,120),'c':(120,90),'d':(100,80),'e':(90,70),'m':(70,50)}
def win(k): return wins()[SIZES[k]][0]
def iconic(k):
    v=prop(win(k),'WM_STATE'); return bool(v) and v[0]==3
def icon_width(k):
    v=prop(win(k),'_NET_WM_ICON',1); return v[0] if v else None
def cursor_over(k):  # the pointer image shown over window k
    c=win(k); ax=ctypes.c_int(); ay=ctypes.c_int(); ch=ctypes.c_ulong()
    X.XTranslateCoordinates(dpy,c,root,0,0,ctypes.byref(ax),ctypes.byref(ay),ctypes.byref(ch))
    w,h=geom(c); X.XWarpPointer(dpy,0,root,0,0,0,0,ax.value+w//2,ay.value+h//2); X.XSync(dpy,0); time.sleep(0.4)
    im=XF.XFixesGetCursorImage(dpy).contents
    return (im.width,im.height,tuple(im.pixels[i]&0xffffffff for i in range(im.width*im.height)))
def hidden(img): return all((p>>24)==0 for p in img[2])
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
res=[]
def check(name,cond,info=''): res.append(cond); print(('PASS ' if cond else 'FAIL ')+name+(('  '+str(info)) if not cond else ''),flush=True)
prog=subprocess.Popen([PROG],env=env,stdout=subprocess.DEVNULL,stderr=open('prog.err','w'))
try:
    check('mw8 started', waitstate(1))
    check('_NEWSCREEN(img, "MINIMIZED") opens minimized', rec('N')==[-1], rec('N'))
    st={k:iconic(k) for k in ('main','a','b','c')}
    check('_SCREENICON minimizes every window', all(st.values()), st)
    check('_SCREENICON / _SCREENICON(a) / _SCREENICON(0) = -1 while minimized', rec('I1')==[-1,-1,-1], rec('I1'))
    X.XMapWindow(dpy,win('a')); X.XFlush(dpy); time.sleep(0.8); ack(1)
    check('mw8 step 2', waitstate(2))
    st={k:iconic(k) for k in ('main','a','b','c')}
    check('user restores A from the taskbar: the whole group comes back', not any(st.values()), st)
    check('_SCREENICON functions after the group restore = 0', rec('I2')==[0,0,0,0], rec('I2'))
    iw={k:icon_width(k) for k in ('main','a','b','c')}
    check('_ICON per window: main 48, A none (opened before _ICON), B 64 (_ICON ..., b&), C 48 (copied when opened)', iw=={'main':48,'a':None,'b':64,'c':48}, iw)
    ack(2)
    check('mw8 step 3', waitstate(3))
    st={k:iconic(k) for k in ('main','a','b','c')}
    check('_SCREENICON b&: only B minimized', st=={'main':False,'a':False,'b':True,'c':False}, st)
    check('_SCREENICON = 0, _SCREENICON(b) = -1, _SCREENICON(a) = 0', rec('I3')==[0,-1,0], rec('I3'))
    X.XMapWindow(dpy,win('b')); X.XFlush(dpy); time.sleep(0.6)
    st={k:iconic(k) for k in ('main','a','b','c')}
    check('user restores B: only B (it was not a group)', not any(st.values()), st)
    X.XIconifyWindow(dpy,win('a'),0); X.XFlush(dpy); time.sleep(0.6); ack(3)
    check('mw8 step 4', waitstate(4))
    check('user minimized A himself: _SCREENICON(a) = -1, B and main = 0', rec('I4')==[-1,0,0], rec('I4'))
    st={k:iconic(k) for k in ('main','a','b','c')}
    check('_SCREENICON again: everything minimized', all(st.values()), st)
    X.XMapWindow(dpy,win('main')); X.XFlush(dpy); time.sleep(0.8)
    st={k:iconic(k) for k in ('main','a','b','c')}
    check('user restores main: B and C come back, A (minimized by the user) stays', st=={'main':False,'a':True,'b':False,'c':False}, st)
    ack(4)
    check('mw8 step 5', waitstate(5))
    check('_SCREENICON functions agree', rec('I5')==[0,-1,0,0], rec('I5'))
    check('errors: _SCREENICON 5 / freed window / _SCREENICON(freed) / _SCREENICON(5) = 258', rec('E1')==[258] and rec('E2')==[258] and rec('E3')==[0,258] and rec('E4')==[258], (rec('E1'),rec('E2'),rec('E3'),rec('E4')))
    X.XMapWindow(dpy,win('a')); X.XFlush(dpy); time.sleep(0.6)
    check('user restores A: only A', not iconic('a') and not iconic('main'))
    cur={k:cursor_over(k) for k in ('main','a','b')}
    check('_MOUSEHIDE: pointer hidden over the main window only', hidden(cur['main']) and not hidden(cur['a']) and not hidden(cur['b']), {k:hidden(v) for k,v in cur.items()})
    arrow=cur['a']
    ack(5)
    check('mw8 step 6', waitstate(6))
    cur={k:cursor_over(k) for k in ('main','a','b','d')}
    check('per window: main hidden, A crosshair, B hidden, D (new) the standard arrow',
          hidden(cur['main']) and not hidden(cur['a']) and cur['a']!=arrow and hidden(cur['b']) and cur['d']==arrow, {k:(v[0],v[1],hidden(v)) for k,v in cur.items()})
    check('_MOUSEHIDDEN[(h&)]', rec('C6')==[-1,0,-1,0], rec('C6'))
    cross=cur['a']
    ack(6)
    check('mw8 step 7', waitstate(7))
    cur={k:cursor_over(k) for k in ('main','a','d')}
    check('_MOUSECURSOR img&, d&: 16x16 over D only; A keeps the crosshair, main hidden',
          (cur['d'][0],cur['d'][1])==(16,16) and not hidden(cur['d']) and cur['a']==cross and hidden(cur['main']), {k:(v[0],v[1],hidden(v)) for k,v in cur.items()})
    ack(7)
    check('mw8 step 8', waitstate(8))
    cur={k:cursor_over(k) for k in ('main','b')}
    check('_MOUSESHOW: main visible again with the standard arrow, B still hidden', cur['main']==arrow and hidden(cur['b']), {k:(v[0],v[1],hidden(v)) for k,v in cur.items()})
    ack(8)
    check('mw8 finished', waitstate(10))
finally:
    try: prog.kill()
    except: pass
    wm.kill(); xv.kill()
print('RESULT',sum(res),'/',len(res))
