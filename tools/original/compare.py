"""Independent model of the rules in docs/mechanics.md, compared with dumps from harness.exe."""
import sys,struct,numpy as np
from collections import Counter
L=np.longdouble;f4=np.float32
def R(x): return int(np.rint(x))
def T(x): return int(np.trunc(x))
H=22629-4-25*201-0x44c0; CS=0x44c0;GS=25*201;SN=CS+GS+4
dm=open(sys.argv[3] if len(sys.argv)>3 else 'dim.dat','rb').read()
M=np.frombuffer(dm[:12000],'<f8'); REQ=[tuple(dm[12057+44*i+41:12057+44*i+44]) for i in range(8)]
class St:
    def __init__(s,b): s.c=bytearray(b[:CS]);s.g=bytearray(b[CS:CS+GS])
    def i(s,n,o): return struct.unpack_from('<i',s.c,(n-1)*0x370+o)[0]
    def si(s,n,o,v): struct.pack_into('<i',s.c,(n-1)*0x370+o,int(v))
    def f(s,n,o): return L(struct.unpack_from('<f',s.c,(n-1)*0x370+o)[0])
    def sf(s,n,o,v): struct.pack_into('<f',s.c,(n-1)*0x370+o,float(f4(v)))
    def h(s,n,o): return struct.unpack_from('<h',s.c,(n-1)*0x370+o)[0]
    def sh(s,n,o,v): struct.pack_into('<h',s.c,(n-1)*0x370+o,v)
    def b(s,n,o): return s.c[(n-1)*0x370+o]
    def sb(s,n,o,v): s.c[(n-1)*0x370+o]=v
    def gb(s,g,o): return s.g[(g-1)*25+o]
    def gs(s,g,o,v): s.g[(g-1)*25+o]=v
def powi(n,e): return T(L(n)**L(e)) if n else 0
def sowable(s,n):
    v=min(s.h(n,0x38),s.i(n,0x120))-s.h(n,0x5e); return max(0,min(v,T(L(s.i(n,0x60))/s.f(n,0xc4))))
def econ(s,K,n=1):
    s.sh(n,0x5e,min(s.h(n,0x5e),s.h(n,0x38))); s.si(n,0x60,s.i(n,0x60)+2*T(s.h(n,0x5e)*s.f(n,0xc4))); s.sh(n,0x5e,0)
    p,a,z=s.i(n,0x120),s.i(n,0x124),s.i(n,0x128); gr=R(L(p+a+z)*s.f(n,0xac)/100+1); cap=L(s.h(n,0x38))*s.f(n,0x94)
    if p+a+z+gr<=cap: s.si(n,0x120,p+gr)
    elif p+a+z<cap: s.si(n,0x120,R(cap)-a-z)
    for k in range(6):
        o=0x90+24*k; pr=T(L(s.i(n,o+12))+L(s.i(n,o+20))*s.f(n,0x10c)); nd=s.i(n,o+16)
        if pr>=nd:
            lv=s.i(n,o)+1; s.si(n,o,lv); pr-=nd; s.si(n,o+16,R(L(lv)*(K/L('1.2'))+nd+K)); s.sf(n,o+4,L(lv)*(s.f(n,o+8)/5)+s.f(n,o+4)+s.f(n,o+8))
        s.si(n,o+12,pr)
    for cnt,idle,e in ((0x124,0x130,'1.6'),(0x128,0x12c,'1.8')):
        w=powi(s.i(n,cnt),np.float64(e)); m=s.i(n,0x58)
        if w<=0: continue
        if m>=w: s.si(n,0x58,m-w); continue
        x=s.i(n,0x60)-T(L(sowable(s,n))*s.f(n,0xc4)+1); g=0
        if x>0: g=T(L(x)*s.f(n,0xdc)); s.si(n,0x60,s.i(n,0x60)-x)
        if m+g>=w: s.si(n,0x58,m+g-w); continue
        s.si(n,0x58,0); q=s.i(n,cnt); d=T(L(q)*(1-L(m+g)/w))+1; q=max(0,q-d); s.si(n,cnt,q); s.si(n,idle,q)
        if e=='1.6':
            for k in range(6): s.si(n,0xa4+24*k,0)
        else:
            for j in range(1,21):
                for k in (4,8,12): s.si(n,0x118+0x1c*j+k,0)
def tr(s,c,j): return [s.i(c,0x118+0x1c*j+4*k) for k in(1,2,3)]
def st(s,c,j,v):
    for k in(1,2,3): s.si(c,0x118+0x1c*j+4*k,v[k-1])
def order(s,me,en,g,prev):
    t=tr(s,me,en);e=sum(tr(s,en,me));best=0;bo=0
    for o in range(1,9):
        r=REQ[o-1]
        if s.gb(g,0x14)>=r[0] and s.gb(g,0x15)>=r[1] and s.b(me,0x365)>=r[2]:
            v=np.float64(0)
            for i in range(3): v=np.float64(L(t[i])*L(M[(o-1)*150+(prev-1)*15+i*3])+L(v)+1)
            if sum(t)<L(e)/L(1.5) and o in(6,7): v=np.float64(v*1000)
            if v>=best: best=v;bo=o
    return bo
def strike(s,a,d,o,prev):
    t=tr(s,a,d);u=tr(s,d,a);prep=2 if s.b(d,0x118+0x1c*a+0x19) else 1
    D=np.float64(0);up=dn=0;W=np.float64(0)
    for i in range(3):
        q=(o-1)*150+(prev-1)*15+i*3
        D=np.float64(L(t[i])*L(M[q])*s.f(a,0xf4)/100/prep+L(D)); W=np.float64(L(u[i])*s.f(d,0xf4)+L(W))
        up+=R(L(t[i])*L(M[q+1]));dn+=R(L(t[i])*L(M[q+2]))
    n=sum(u); k=max(1,R(L(D)/(L(W)/n))) if n else 1
    if k<n:
        c=0
        while c<k:
            for i in range(3):
                if u[i]>0:
                    u[i]-=1;c+=1
                    if c==k:break
        st(s,d,a,u);s.si(d,0x128,s.i(d,0x128)-k); m=sum(t);n-=k
        s.sb(a,0x365,min(100,R(L(s.b(a,0x365)*m+up)/m))); s.sb(d,0x365,max(0,R(L(s.b(d,0x365)*n-dn)/n))); return False
    g=s.b(d,0x130+0x1c*a)
    if g<0xc9: s.gs(g,15,0);s.gs(g,23,2);s.sb(d,0x130+0x1c*a,0)
    s.si(d,0x128,s.i(d,0x128)-n);st(s,d,a,[0]*3);return True
def swap(s,d,a):
    x,y=tr(s,d,a),tr(s,d,d);st(s,d,a,y);st(s,d,d,x)
    g1,g2=s.b(d,0x130+0x1c*a),s.b(d,0x130+0x1c*d);s.sb(d,0x130+0x1c*d,g1);s.sb(d,0x130+0x1c*a,g2)
    if g1:s.gs(g1,15,d)
    if g2:s.gs(g2,15,a)
def att(s,c,j,d): s.sb(c,0x62+2*j,max(0,s.b(c,0x62+2*j)-d))
def capture(sp,n):
    c=f4(L('0.7')+L(sp)/166);t=f4(0)
    for _ in range(n): c=f4(L('0.9995')*c);t=f4(L(t)+c)
    return T(t)
def battle(s,ga,a,v,stat):
    want=None
    order_=sorted([g for g in(1,v,20+v) if s.gb(g,16)],key=lambda g:(-s.gb(g,0x13),g)); 
    skip=set()
    for g in order_:
        if g in skip: continue
        s.gs(g,17,s.gb(g,17)+1); od=s.gb(g,23)
        if od==3: 
            x=s.gb(g,20)+s.gb(g,22)
            s.gs(g,20,min(100,x)); 
            if x>100 and s.gb(g,21)<100: s.gs(g,23,2)
        elif od==2: s.gs(g,21,s.gb(g,21)+5 if s.gb(g,21)<0x60 else 100)
        elif od==0: s.gs(g,21,max(0,s.gb(g,21)-3))
        elif od==1:
            s.si(v,0x368,s.i(v,0x368)+1); s.sb(v,0x63+2*a,s.b(v,0x63+2*a)+2)
            while True:
                border=s.b(v,0x130+0x1c*a)!=0
                if not border: swap(s,v,a)
                n0=sum(tr(s,a,v))
                if n0<=0:
                    stat['noTroops']+=1; break
                att(s,v,a,3); d=s.b(v,0x130+0x1c*a)
                prep=False
                if not d: d=201;s.sb(v,0x130+0x1c*a,201)
                elif s.gb(d,23)==0 and s.gb(g,19)<s.gb(d,19):
                    for j in range(1,s.nc+1): s.sb(v,0x131+0x1c*j,1)
                s.sb(a,0x365,s.gb(g,21));s.sb(v,0x365,s.gb(d,21)); prev=1;r=0;win=None
                while True:
                    r+=1;o=order(s,a,v,g,prev)
                    if strike(s,a,v,o,prev): win=True;break
                    prev=order(s,v,a,d,o)
                    if strike(s,v,a,prev,o): win=False;break
                    if r>19:break
                stat[('border' if border else 'home')+{True:'Win',False:'Loss',None:'Draw'}[win]]+=1
                again=False
                if win and d<201: skip.add(d)
                if win:
                    if border: s.sb(v,0x63+2*a,s.b(v,0x63+2*a)-2);again=True
                    else:
                        att(s,v,a,3);att(s,a,v,5); want=capture(s.gb(g,19),sum(tr(s,a,v)))
                elif win is False: att(s,a,v,4)
                for j in range(1,21):s.sb(v,0x131+0x1c*j,0)
                for q in(g,d):
                    if q<201 and s.gb(q,20)<100: s.gs(q,20,min(100,s.gb(q,20)+r//2))
                s.gs(g,21,max(0,s.gb(g,21)-(5 if border else 10)))
                if d<201:s.gs(d,21,max(0,s.gb(d,21)-5))
                else:s.sb(v,0x130+0x1c*a,0)
                if not border:swap(s,v,a)
                if not again:break
    return want
if __name__=='__main__':
    mode,fn=sys.argv[1:3];bad=Counter();n=0;stat=Counter();ex=[]
    d=open(fn,'rb').read()
    if mode=='econ':
        for p in range(0,len(d)-2*SN+1,2*SN):
            s=St(d[p:]);t=St(d[p+SN:]);nc=sum(1 for j in range(1,21) if s.b(j,0x54)); per=2500/nc;q=int(per/5); q=int(q/3+100) if q>100 else q
            econ(s,L(f4(q/5)));n+=1
            for o in [0x58,0x60,0x120,0x124,0x128,0x12c,0x130]+[0x90+24*k+4*x for k in range(6) for x in range(6)]:
                if s.i(1,o)!=t.i(1,o):bad[hex(o)]+=1;ex.append((n,hex(o),s.i(1,o),t.i(1,o)))
    if mode=='battle':
        for p in range(0,len(d)-2*SN-4+1,2*SN+4):
            v=struct.unpack_from('<i',d,p)[0];s=St(d[p+4:]);t=St(d[p+4+SN:]);s.nc=sum(1 for j in range(1,21) if s.b(j,0x54));a0=s.h(v,0x38);w=battle(s,1,1,v,stat);n+=1
            gain=a0-t.h(v,0x38)
            if w is not None:
                stat['captures']+=1; exp=min(w,a0)
                if gain!=exp: stat['landDiff']+=1; stat['landLess' if gain<exp else 'landMore']+=1
                if gain!=t.h(1,0x52): bad['gainfield']+=1
                q=R(L(a0)/(gain+1)); att(s,v,1,100 if q<4 else 35 if q<6 else 20 if q<8 else 7 if q<11 else 1)
                if t.h(v,0x38)==0:
                    stat['destroyed']+=1
                    for c in(1,v)+tuple(j for j in range(1,s.nc+1) if j not in(1,v)):
                        if c!=v: s.sb(c,0x64,s.b(c,0x64)//1 and R(L(s.b(c,0x64))/3))
            elif gain:bad['gain']+=1
            if w is not None and gain!=min(w,a0): ex.append(('land',n,w,gain,a0))
            for x_,y_ in((1,v),(v,1)):
                if not t.b(x_,0x118+0x1c*y_):
                    stat['notNeighbour']+=1; s.si(x_,0x12c,s.i(x_,0x12c)+sum(tr(s,x_,y_))); st(s,x_,y_,[0]*3); g_=s.b(x_,0x130+0x1c*y_)
                    if g_: s.gs(g_,15,0);s.gs(g_,23,2);s.sb(x_,0x130+0x1c*y_,0)
            for c in (1,v):
                for j in (1,v):
                    if t.h(v,0x38)==0 and c==v: continue
                    for o in(0x62+2*j,0x63+2*j,0x130+0x1c*j):
                        if s.b(c,o)!=t.b(c,o):bad[('b',c==v,hex(o-2*j if o<0x100 else 0x130),j==v)]+=1;ex.append((n,c,j,hex(o),s.b(c,o),t.b(c,o)))
                    if tr(s,c,j)!=tr(t,c,j):bad[('troops',c==v,j==v)]+=1;ex.append((n,c,j,tr(s,c,j),tr(t,c,j)))
                if s.i(c,0x128)!=t.i(c,0x128):bad['soldiers']+=1
            for g in(1,v,20+v):
                x,y=bytes(s.g[(g-1)*25+15:g*25-1]),bytes(t.g[(g-1)*25+15:g*25-1])
                if x!=y:bad[('gen','atk' if g==1 else 'home' if g==v else 'border')]+=1;ex.append((n,g,list(x),list(y)))
    if mode in('price','capture'):
        for l in open(fn):
            x=list(map(int,l.split()));n+=1
            if mode=='price':
                W,N,age,sp,wi,sk,r=x; m=R(L(W*W)/N*(L(sp)+1)/4*[1,3,9,18,36][wi-1]/(L(age)/15)*(T((L(sk)*L('0.3'))**L(np.float64(1.15)))+1))
            else: sp,so,r=x;m=capture(sp,so)
            if m!=r:bad['value']+=1;ex.append((x,m))
    print(mode,'cases',n,'mismatches',dict(bad),dict(stat));print('  examples',ex[:6])
