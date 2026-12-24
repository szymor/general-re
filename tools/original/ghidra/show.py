import re,sys,struct
d=open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'../../../General/general.exe'),'rb').read()
def rd(a,n):
    if 0x401000<=a<0x535778: o=a-0x401000+0x400
    elif 0x536000<=a<0x5385d8: o=a-0x536000+0x134c00
    else: return None
    return d[o:o+n]
G={0x55b80d:'nCountries',0x55b810:'C',0x55fcd4:'G',0x539cf4:'LANG',0x5521d4:'nSci',0x5610d0:'mapW',0x55fcd0:'nAlive',0x537ccc:'MAP',0x537bdc:'cheapGen',0x561408:'x561408'}
F={0x38:'area',0x54:'alive',0x5c:'f5c',0x5e:'sown',0x60:'grain',0x94:'sciUrban',0xac:'sciDemog',0xc4:'sciAgrar',0xdc:'sciFin',0xf4:'sciMil',0x10c:'sciSci',0x120:'peasants',0x124:'f124',0x128:'f128',0x12c:'f12c'}
def ptr(m):
    a=int(m[1],16);v=struct.unpack('<I',rd(a,4))[0]
    return G.get(v,'g_%x'%v)
def flt(m):
    a=int(m[2],16);b=rd(a,10)
    if not b: return m[0]
    f=struct.unpack('<f',b[:4])[0];db=struct.unpack('<d',b[:8])[0]
    e=struct.unpack('<H',b[8:])[0];mn=struct.unpack('<Q',b[:8])[0]
    x=(mn/2**63)*2.0**((e&0x7fff)-16383)*(-1 if e&0x8000 else 1) if mn>>63 and 16300<(e&0x7fff)<16450 else None
    if x is not None and abs(x)<1e9 and 'longdouble' in (m[1] or '') : return 'X%g'%x
    if x is not None and abs(f)<1e-6: return 'X%.6g'%x
    if m[1] and 'double' in m[1]: return 'D%.8g'%db
    return ('F%.7g'%f)+('|X%.6g'%x if x is not None else '')
t=open(sys.argv[1]).read();P={int(p[:8],16):p for p in re.split(r'\n//@@ ',t)[1:]}
for r in sys.argv[2:]:
    lo,hi=(int(x,16) for x in (r.split('-')+[r])[:2])
    for a in sorted(P):
        if not lo<=a<=hi: continue
        b=P[a]
        b=re.sub(r'\n  [A-Za-z_][\w]* \*{0,2}(?:[a-zA-Z]+Var\d+|local_\w+|in_\w+|extraout\w+|unaff_\w+|auStack\w+|[a-z]{1,3}Stack\w+)( \[\d+\])*;','',b)
        b=re.sub(r'PTR_\w+?_00(53[78]\w{3})',ptr,b)
        b=re.sub(r'(\(double\)|\(longdouble\)|\(float10\))?_DAT_00(5\w{5})',flt,b)
        b=re.sub(r' \+ -0x([0-9a-f]+)',lambda m:(lambda o:' +F[%s]'%(F.get(o,'%x'%o)))(0x370-int(m[1],16)) if 0x19<int(m[1],16)<=0x370 else m[0],b)
        b=re.sub(r' \+ -(600)',lambda m:' +F[%x]'%(0x370-600),b)
        b=re.sub(r'\(uint\)\(byte\)|\(undefined \d?\)|\(longlong\)|/\* WARNING.*?\*/\n','',b)
        b=re.sub(r'DAT_00536008 = DAT_00536008 \* 0x8088405 \+ 1','RND',b)
        b=re.sub(r'(\(double\))?DAT_00536008 \* DAT_0053606c','rnd()',b)
        b=re.sub(r'\n\s*\n','\n',b); b=re.sub(r'\n( +)',lambda m:'\n'+' '*(len(m[1])//2 if len(m[1])<40 else 12),b)
        b=re.sub(r'\n[^\n]*(LStrArrayClr|LStrClr|in_FS_OFFSET|&LAB_00|register0x)[^\n]*','',b)
        print('//@@',b)
