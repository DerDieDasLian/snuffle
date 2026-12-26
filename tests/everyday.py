#!/usr/bin/env python3
"""Does everyday things in several file managers with real key presses and measures how long they take.

HOME=/some/empty/dir python3 tests/everyday.py ROUNDS [program,program]

Never run it in your normal session: it types into whatever window is focused, and one step deletes files. Give it a
sway of its own, for example WLR_BACKENDS=headless, with its own D-Bus session and best inside a sandbox such as bwrap.
It needs xkbcli.

It prints one JSON line per run, times in ms: "go" opens /usr/bin by typing its path, "copy" copies 1,000 files,
"big" copies one file of 1 GB to BIG (default /tmp/bigto, another file system), "trash" moves the 1,000 files to the trash, "scroll" is the processor
time for 20 pages in /usr/bin, "pss" the memory in MB after all of that. "asked" means the program
wanted a confirmation first, the time counts from the answer.
"""
import glob,json,os,random,re,shutil,signal,subprocess,sys,time,socket,struct
A={'snuffle':['snuffle'],'thunar':['thunar'],'pcmanfm-qt':['pcmanfm-qt'],'nemo':['nemo'],'dolphin':['dolphin'],'nautilus':['nautilus','--new-window']}
H=os.environ['HOME']; T=H+'/t'; BIG=os.environ.get('BIG','/tmp/bigto'); SHOT=os.environ.get('SHOT')
class Keyboard:
    """A virtual keyboard with the normal US layout, spoken directly over the Wayland socket."""
    K={**{c:i+16 for i,c in enumerate('qwertyuiop')},**{c:i+30 for i,c in enumerate('asdfghjkl')},**{c:i+44 for i,c in enumerate('zxcvbnm')},**{c:i+2 for i,c in enumerate('1234567890')},'-':12,'.':52,'/':53,' ':57,'Return':28,'Delete':111,'Next':109,'ctrl':29}
    def __init__(s):
        s.c=socket.socket(socket.AF_UNIX); s.c.connect(os.environ['XDG_RUNTIME_DIR']+'/'+os.environ['WAYLAND_DISPLAY']); s.send(1,1,struct.pack('I',2)); s.send(1,0,struct.pack('I',3)); g={}; buf=b''
        while True:
            buf+=s.c.recv(65536); done=False
            while len(buf)>=8 and len(buf)>=(n:=struct.unpack_from('I',buf,4)[0]>>16):
                o,h=struct.unpack_from('II',buf); m,buf=buf[8:n],buf[n:]
                if o==2 and h&65535==0: name,l=struct.unpack_from('II',m); g[m[8:8+l-1].decode()]=name
                done|=o==3
            if done: break
        for i,n in ((4,'wl_seat'),(5,'zwp_virtual_keyboard_manager_v1')):
            b=n.encode()+b'\0'; s.send(2,0,struct.pack('II',g[n],len(b))+b+bytes(-len(b)%4)+struct.pack('II',1,i))
        s.send(5,0,struct.pack('II',4,6))
        m=subprocess.run(['xkbcli','compile-keymap','--layout','us'],capture_output=True,check=True).stdout+b'\0'; f=os.memfd_create('keymap'); os.write(f,m)
        socket.send_fds(s.c,[s.msg(6,0,struct.pack('II',1,len(m)))],[f]); time.sleep(.3)
    def msg(s,o,op,d): return struct.pack('II',o,(8+len(d))<<16|op)+d
    def send(s,*a): s.c.sendall(s.msg(*a))
    def put(s,k,on): s.send(6,1,struct.pack('III',int(time.monotonic()*1000)&0xffffffff,s.K[k],on))
    def tap(s,k): s.put(k,1); time.sleep(.008); s.put(k,0); time.sleep(.004)
    def ctrl(s,k): s.put('ctrl',1); s.send(6,2,struct.pack('IIII',4,0,0,0)); s.tap(k); s.put('ctrl',0); s.send(6,2,bytes(16))
def key(k): KB.tap(k)
def ctrl(k): KB.ctrl(k)
def tree(p):
    kids={}
    for s in glob.glob('/proc/[0-9]*/stat'):
        try: a=open(s).read().rsplit(')',1)[1].split()
        except OSError: continue
        i=int(s.split('/')[2]); kids.setdefault(int(a[1]),[]).append(i)
    out=[p]
    for x in out: out+=kids.get(x,[])
    ns=0
    for x in out:
        for f in glob.glob(f'/proc/{x}/task/*/schedstat'):
            try: ns+=int(open(f).read().split()[0])
            except (OSError,IndexError): pass
    return out,ns/1e6 # Rechenzeit in ms
def quiet(p,t0,to=40):
    h=[]
    while time.monotonic()-t0<to:
        c=tree(p)[1]; n=time.monotonic(); h.append((n,c)); old=[x for x in h if x[0]<=n-1]
        if old and c-old[-1][1]<=10: b=old[-1][1]-3; return round((next(t for t,x in h if x>=b)-t0)*1000)
        time.sleep(.01)
def state(d):
    try: l=[e.stat().st_size for e in os.scandir(d) if not e.name.endswith('.part')]
    except OSError: return -1,-1
    return len(l),sum(l)
def until(f,t0,to=30):
    while time.monotonic()-t0<to:
        if f(): return round((time.monotonic()-t0)*1000)
        time.sleep(.003)
def go(p,d):
    ctrl('l'); time.sleep(.4); [key(c) for c in d]; time.sleep(.5); t0=time.monotonic(); key('Return'); return quiet(p,t0)
def shot(n):
    if SHOT: subprocess.run(['grim',f'{SHOT}-{n}.png'],capture_output=True)
def front(name):
    t=json.loads(subprocess.run(['swaymsg','-t','get_tree'],capture_output=True,text=True,check=True).stdout); q=[t]
    for n in q: q+=n.get('nodes',[])+n.get('floating_nodes',[])
    return any(n.get('focused') and re.search(rf'(^|/){name}( |$|/)',n.get('name') or '') for n in q)
def run(a):
    shutil.rmtree(T,ignore_errors=True); shutil.rmtree(H+'/.local/share/Trash',ignore_errors=True)
    shutil.rmtree(BIG,ignore_errors=True); os.makedirs(BIG)
    for d in ('from','to','bigfrom'): os.makedirs(f'{T}/{d}')
    r=random.Random(1)
    for i in range(1000): open(f'{T}/from/file {i:04}.txt','wb').write(r.randbytes(r.randrange(2000,60000)))
    with open(T+'/bigfrom/film.bin','wb') as f:
        for i in range(1024): f.write(r.randbytes(1<<20))
    os.sync(); want=state(T+'/from'); big=state(T+'/bigfrom'); o={'a':a}
    P=subprocess.Popen([*A[a],T],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,start_new_session=True); p=P.pid
    try:
        time.sleep(1); quiet(p,time.monotonic()); o['go']=go(p,'/usr/bin'); shot(a+'-1go')
        for n,s,d,w in (('copy','from',T+'/to',want),('big','bigfrom',BIG,big)):
            go(p,f'{T}/{s}'); ctrl('a'); time.sleep(.3); ctrl('c'); time.sleep(.3); go(p,d); t0=time.monotonic(); ctrl('v'); o[n]=until(lambda:state(d)==w,t0); quiet(p,time.monotonic()); shot(f'{a}-2{n}')
        go(p,T+'/to')
        # Kam eine Taste nicht an, steht das Programm im falschen Ordner: dann auf keinen Fall loeschen
        if o['copy'] is None or o['big'] is None or not front('to'): raise RuntimeError('keys got lost, stopped before deleting')
        ctrl('a'); time.sleep(.3); t0=time.monotonic(); key('Delete'); gone=lambda:state(T+'/to')[0]==0
        o['trash']=until(gone,t0,2.5 if state(T+'/to')[0]==1000 else 20)
        if o['trash'] is None: shot(a+'-3ask'); t0=time.monotonic(); key('Return'); o['trash']=until(gone,t0,20); o['asked']=True
        o['trashed']=len(os.listdir(H+'/.local/share/Trash/files')) if os.path.isdir(H+'/.local/share/Trash/files') else 0
        quiet(p,time.monotonic()); shot(a+'-4trash')
        go(p,'/usr/bin'); c=tree(p)[1]
        for _ in range(20): key('Next'); time.sleep(.02)
        quiet(p,time.monotonic()); o['scroll']=round(tree(p)[1]-c); shot(a+'-5scroll')
        o['pss']=round(sum(int(re.search(r'\nPss:\s+(\d+)',open(f'/proc/{x}/smaps_rollup').read())[1]) for x in tree(p)[0])/1024,1)
    finally:
        os.killpg(p,signal.SIGKILL); P.wait(); time.sleep(.3)
    return o
if __name__=='__main__':
    KB=Keyboard()
    apps=sys.argv[2].split(',') if len(sys.argv)>2 else list(A)
    for k in range(int(sys.argv[1])):
        for a in apps[k%len(apps):]+apps[:k%len(apps)]:
            try: print(json.dumps(run(a)),flush=True)
            except Exception as e: print(json.dumps({'a':a,'error':repr(e)}),flush=True)
