#!/usr/bin/env python3
"""Compares file managers: first frame, memory, and time to finish opening a big folder.

DIRS=/some/dir python3 tests/compare.py start|empty|many ROUNDS [program,program]

DIRS holds two folders: "empty", and "many" with 100,000 empty files. Run it in a separate session, so nothing
opens on your desktop and no program is already running in the background:

    dbus-run-session weston --backend=headless --renderer=gl --socket=w
    WAYLAND_DISPLAY=w QT_QPA_PLATFORM=wayland GDK_BACKEND=wayland DIRS=... dbus-run-session python3 tests/compare.py many 4

It prints one JSON line per run. Round 0 only warms up the caches. "frame" is the first drawn frame in ms, "quiet" the
time in ms until the program needed no more processor time for a second, "pss" and "rss" the memory in MB.
"""
import subprocess,os,sys,time,threading,signal,re,json,glob
D=os.environ['DIRS']+'/'; TCK=os.sysconf('SC_CLK_TCK')
A={'snuffle':['snuffle'],'thunar':['thunar'],'pcmanfm-qt':['pcmanfm-qt'],'nemo':['nemo'],'dolphin':['dolphin'],'nautilus':['nautilus','--new-window']}
def tree(p):
    kids={}
    for s in glob.glob('/proc/[0-9]*/stat'):
        try: t=open(s).read()
        except OSError: continue
        a=t.rsplit(')',1)[1].split(); kids.setdefault(int(a[1]),[]).append((int(s.split('/')[2]),int(a[11])+int(a[12])))
        if int(s.split('/')[2])==p: me=(p,int(a[11])+int(a[12]))
    out=[me]; q=[p]
    while q:
        for c in kids.get(q.pop(),[]): out.append(c); q.append(c[0])
    return out
def mem(ps):
    pss=rss=0
    for p,_ in ps:
        try: t=open(f'/proc/{p}/smaps_rollup').read()
        except OSError: continue
        pss+=int(re.search(r'\nPss:\s+(\d+)',t)[1]); rss+=int(re.search(r'\nRss:\s+(\d+)',t)[1])
    return round(pss/1024,1),round(rss/1024,1)
class Run:
    def __init__(s,app,d):
        s.frame=None; s.log=[]; s.t0=time.monotonic()
        s.p=subprocess.Popen(A[app]+[D+d],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,env={**os.environ,'WAYLAND_DEBUG':'1'},start_new_session=True)
        threading.Thread(target=s.read,daemon=True).start()
    def read(s):
        top=att=False
        for l in s.p.stderr:
            if s.frame: continue
            if b'get_toplevel' in l: top=True
            elif b'.attach(wl_buffer' in l: att=True
            elif top and att and b'wl_surface' in l and b'.commit()' in l: s.frame=(time.monotonic()-s.t0)*1000
            if len(s.log)<400: s.log.append(l)
    def wait(s,to=15):
        while not s.frame and time.monotonic()-s.t0<to and s.p.poll() is None: time.sleep(.002)
        return s.frame
    def quiet(s,to=60):
        last=0; lt=time.monotonic(); hist=[]
        while time.monotonic()-s.t0<to:
            c=sum(x for _,x in tree(s.p.pid)); n=time.monotonic(); hist.append((n,c))
            old=[x for x in hist if x[0]<=n-1]
            if old and c-old[-1][1]<=3:
                base=old[-1][1]; return (next(t for t,x in hist if x>=base)-s.t0), c/TCK
            time.sleep(.02)
        return None,c/TCK
    def end(s):
        try: os.killpg(s.p.pid,signal.SIGKILL)
        except OSError: pass
        s.p.wait(); time.sleep(.15)
mode=sys.argv[1]; apps=sys.argv[3].split(',') if len(sys.argv)>3 else list(A); n=int(sys.argv[2])
for k in range(n+1):
    for a in apps[k%len(apps):]+apps[:k%len(apps)]:
        r=Run(a,'many' if mode=='many' else 'empty'); f=r.wait(); o={'a':a,'k':k,'m':mode,'frame':f and round(f,1)}
        if f is None: o['log']=[x.decode(errors='replace')[:200] for x in r.log[-6:]]
        if mode!='start' and f: q,c=r.quiet(); o['quiet']=q and round(q*1000); o['cpu']=c; o['pss'],o['rss']=mem(tree(r.p.pid)); o['n']=len(tree(r.p.pid))
        if mode=='start': time.sleep(.1)
        r.end(); print(json.dumps(o),flush=True)
