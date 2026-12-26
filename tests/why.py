#!/usr/bin/env python3
"""Shows where two of the times in the README come from. Needs g++, pkg-config and the Qt 6 headers.

python3 tests/why.py [path to snuffle]

1. Start: Snuffle next to an almost empty Qt window. "total" counts from the command until the window is ready,
   "inside" from the first line of main(). The rest is Linux loading the program and its libraries. Both draw
   without a screen (offscreen), so nothing opens and the numbers are lower than with a real window.
2. Copying: 1,000 small files cloned in the current folder, straight to their name or first to a temporary name.

It prints one JSON line per result, medians in ms. Settings and files go to a new folder that is removed at the end.
"""
import fcntl,json,os,re,shutil,statistics,subprocess,sys,tempfile,time
SNUFFLE=os.path.abspath(sys.argv[1]) if len(sys.argv)>1 else shutil.which('snuffle')
WINDOW=r'''#include <QtWidgets>
#include <cstdio>
int main(int c, char **v) {
    QElapsedTimer t; t.start();
    QApplication a(c, v);
    QMainWindow w; auto *l = new QTreeView; l->setModel(new QStandardItemModel(5, 3, l)); w.setCentralWidget(l); w.resize(1000, 650); w.show();
    QTimer::singleShot(0, [&] { std::printf("start %lld ms\n", static_cast<long long>(t.elapsed())); std::fflush(stdout); });
    return a.exec();
}'''
med=lambda v: round(statistics.median(v),1)
def start(d):
    open(d+'/w.cpp','w').write(WINDOW)
    flags=subprocess.check_output(['pkg-config','--cflags','--libs','Qt6Widgets'],text=True).split()
    subprocess.run(['g++','-O2','-fPIC',d+'/w.cpp','-o',d+'/w',*flags],check=True)
    os.makedirs(d+'/home/empty'); os.mkdir(d+'/run',0o700)
    env={'PATH':'/usr/bin','HOME':d+'/home','XDG_RUNTIME_DIR':d+'/run','LANG':'en_US.UTF-8','QT_QPA_PLATFORM':'offscreen','SNUFFLE_BENCH':'1','DBUS_SESSION_BUS_ADDRESS':'unix:path=/nonexistent'}
    r={'empty Qt window':[],'snuffle':[]}
    for i in range(21): # the first round only warms up the caches
        for n,c in (('empty Qt window',[d+'/w']),('snuffle',[SNUFFLE,d+'/home/empty'])):
            t=time.monotonic(); p=subprocess.Popen(c,env=env,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
            line=p.stdout.readline(); all_=(time.monotonic()-t)*1000; p.kill(); p.wait()
            if i: r[n].append((all_,int(re.search(r'start (\d+)',line)[1])))
    for n,v in r.items(): print(json.dumps({'test':'start','program':n,'total':med([x[0] for x in v]),'inside':med([x[1] for x in v])}))
def copy(d):
    os.mkdir(d+'/from')
    for i in range(1000): open(f'{d}/from/{i}','wb').write(os.urandom(31000))
    r={'straight':[],'temporary name':[]}
    for i in range(11):
        for way in r:
            to=d+'/to'; os.mkdir(to); t=time.monotonic()
            for k in range(1000):
                a=os.open(f'{d}/from/{k}',os.O_RDONLY); name=f'{to}/{k}'; part=f'{to}/.part-{k}' if way!='straight' else name
                b=os.open(part,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
                try: fcntl.ioctl(b,0x40049409,a) # FICLONE, shares the data on Btrfs and XFS
                except OSError: os.sendfile(b,a,0,31000)
                os.close(a); os.close(b)
                if part!=name: os.rename(part,name)
            if i: r[way].append((time.monotonic()-t)*1000)
            shutil.rmtree(to)
    for n,v in r.items(): print(json.dumps({'test':'copy 1000 files','way':n,'ms':med(v)}))
with tempfile.TemporaryDirectory(dir='.',prefix='.why-') as d:
    d=os.path.abspath(d); start(d); copy(d)
