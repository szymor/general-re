/* Runs individual functions of the original general.exe 4.5h outside its UI.
   See README.md. The program file itself is not included. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define B(a) (*(volatile unsigned char*)(a))
#define D(a) (*(volatile int*)(a))
#define W(a) (*(volatile short*)(a))
#define FL(a) (*(volatile float*)(a))
#define CR(i) (0x55b810+0x370*((i)-1))
#define GR(i) (0x55fcd4+25*((i)-1))
static int call(unsigned f,int a,int d,int c,int ns,int*st){ int r; unsigned sp;
 __asm__ volatile("pushal\n mov %%esp,%%edi\n mov %[ns],%%ecx\n mov %[st],%%esi\n 1: test %%ecx,%%ecx\n jz 2f\n push (%%esi)\n add $4,%%esi\n dec %%ecx\n jmp 1b\n 2:\n push %%edi\n pop _saved_\n mov %[a],%%eax\n mov %[d],%%edx\n mov %[c],%%ecx\n mov %[f],%%ebx\n call *%%ebx\n mov _saved_,%%esp\n mov %%eax,_ret_\n popal\n"
 ::[ns]"m"(ns),[st]"m"(st),[a]"m"(a),[d]"m"(d),[c]"m"(c),[f]"m"(f):"memory","cc"); extern int ret_; return ret_; }
int ret_; int saved_; 
__asm__(".globl _saved_\n.globl _ret_\n");
static LONG WINAPI eh(EXCEPTION_POINTERS*e){ printf("EXC %lx at %p addr %lx eax=%lx edx=%lx\n",e->ExceptionRecord->ExceptionCode,e->ExceptionRecord->ExceptionAddress,(long)e->ExceptionRecord->ExceptionInformation[1],e->ContextRecord->Eax,e->ContextRecord->Edx); unsigned*s=(unsigned*)e->ContextRecord->Esp; for(int i=0;i<60;i++) if(s[i]>0x401000&&s[i]<0x536000) printf(" %x",s[i]); printf("\n"); fflush(stdout); ExitProcess(3);}
static void rets(unsigned a,int n){ B(a)=0x31;B(a+1)=0xc0;B(a+2)=0xc2;B(a+3)=n;B(a+4)=0;}
static unsigned*dummy; static int deadafter=1;
static unsigned rs=12345; static int rr(int n){ rs=rs*1664525u+1013904223u; return (int)(((unsigned long long)rs*n)>>32);}
static FILE*o;
static void snap(){ fwrite((void*)0x55b810,1,0x44c0,o); fwrite((void*)0x55fcd4,1,25*201,o); fwrite((void*)0x536008,1,4,o);}
static void newgame(int w,int n,unsigned seed){
 memset((void*)0x55b810,0,0x44c0); memset((void*)0x55fcd4,0,25*201);
 B(0x55b80d)=n; B(0x5610d0)=w; D(0x536008)=seed; B(0x5613e0)=1; B(0x5610d8)=0;
 int st[2]={0,w}; /* TMap.Create(cls,1,w ; n?,0,h) */
 int s3[3]={w,0,n}; D(0x537ccc)=call(0x4edd44,D(0x4edcb0),1,w,3,s3);
 call(0x4f0298,D(0x537ccc),0,0,0,0);
 double per=(double)(w*w)/n; int need=(int)(float)(per/5); if(need>100) need=(int)((float)need/3+100); FL(0x53ac00)=(float)need/5;
 int p=call(0x4035bc,3,0,0,0,0)+1;
 for(int i=1;i<=n;i++){ unsigned c=CR(i); W(c+0x38)=call(0x4ee660,D(0x537ccc),i,0,0,0); B(c+4)=2;B(c+5)='C';B(c+6)='A'+i-1; B(c+0x54)=1; D(c+0x8c)=p; p=p%3+1;
  int q=(int)__builtin_rintl((long double)(w*w)/n/1.1L); D(c+0x60)=2*q; D(c+0x120)=q;
  for(int j=1;j<=20;j++) B(c+0x62+2*j)=100;
  static const float v[6]={1,3,1,10,100,1},t[6]={.07f,.2f,.05f,.5f,10,.1f};
  for(int k=0;k<6;k++){unsigned s=c+0x90+24*k; FL(s+4)=v[k];FL(s+8)=t[k];D(s+16)=need;} }
 for(int g=1;g<=201;g++){ B(GR(g)+15)=0; call(0x5012cc,g,0,0,0,0);} 
 call(0x5014fc,0,0,0,0,0);
}
/* state, then the cells of every country in the original's own order */
static void snapmap(){ snap(); unsigned m=D(0x537ccc),r=D(m+16); for(int i=0;i<20;i++){ unsigned short z=i<B(0x55b80d)?*(unsigned short*)(r+16*i):0; fwrite(&z,2,1,o);} for(int i=0;i<B(0x55b80d);i++) fwrite((void*)D(r+16*i+8),2,*(unsigned short*)(r+16*i),o); }
static int alive(){int k=0;for(int i=1;i<=B(0x55b80d);i++)k+=B(CR(i)+0x54);return k;}
static HANDLE mt; static DWORD WINAPI wd(void*u){ for(int k=0;k<4;k++){Sleep(1200); CONTEXT c; c.ContextFlags=CONTEXT_FULL; SuspendThread(mt); GetThreadContext(mt,&c); unsigned*q=(unsigned*)c.Esp; int n=0; char b[600];int l=sprintf(b,"WD eip %lx:",c.Eip); for(int i=0;i<4000&&n<14;i++){ if(IsBadReadPtr(q+i,4))break; if(q[i]>0x4ed000&&q[i]<0x535778&&*(unsigned char*)(q[i]-5)==0xe8){l+=sprintf(b+l," %x",q[i]);n++;}} ResumeThread(mt); fprintf(stderr,"%s\n",b);} return 0;}
int main(int ac,char**av){ if(getenv("WD")){DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&mt,0,0,DUPLICATE_SAME_ACCESS); CreateThread(0,0,wd,0,0,0);} SetUnhandledExceptionFilter(eh); setvbuf(stdout,0,_IONBF,0);
 FILE*f=fopen(av[1],"rb"); static unsigned char x[1600000]; fread(x,1,sizeof x,f); fclose(f);
 {DWORD q; MEMORY_BASIC_INFORMATION mi; if(!VirtualProtect((void*)0x401000,0x1af000,PAGE_EXECUTE_READWRITE,&q)){ DWORD e=GetLastError(); for(char*p=(char*)0x400000;p<(char*)0x5c0000;){VirtualQuery(p,&mi,sizeof mi);printf("%p %lx st %lx pr %lx ty %lx\n",mi.BaseAddress,(long)mi.RegionSize,mi.State,mi.Protect,mi.Type);p=(char*)mi.BaseAddress+mi.RegionSize;} printf("protect fail %lu\n",e);return 1;}}
 struct{unsigned va,ra,sz;}s[]={{0x401000,0x400,0x134778},{0x536000,0x134c00,0x25d8},{0x562000,0x137200,0x2f90}};
 for(int i=0;i<3;i++)memcpy((void*)s[i].va,x+s[i].ra,s[i].sz);
 for(unsigned*d=(unsigned*)0x562000;d[3];d+=5){HMODULE m=LoadLibraryA((char*)(0x400000+d[3])); unsigned*t=(unsigned*)(0x400000+d[4]),*n=(unsigned*)(0x400000+(d[0]?d[0]:d[4])); for(;*n;n++,t++){ void*p=m?(void*)GetProcAddress(m,(*n>>31)?(char*)(*n&0xffff):(char*)(0x400000+*n+2)):0; *t=(unsigned)p; }}
 /* stubs */
 unsigned r0[]={0x404cd8,0x404cb4,0x404d08,0x404d4c,0x404f28,0x409918,0x4332a8,0x500c40,0x50265c,0x502844,0x404f60,0x504d44,0x45e9a8,0x447e18,0x447e28,0x447c08,0x405174,0x5138f4,0x404fd0,0x404f8c,0x507e5c,0x45eab8};
 for(int i=0;i<sizeof r0/4;i++)rets(r0[i],0);
 rets(0x4ae094,4);rets(0x40aa90,4);rets(0x5025d0,4);rets(0x409a04,8);
 ;{unsigned char c[]={0x59,0x8d,0x24,0x94,0x51,0xc3};memcpy((void*)0x405044,c,6);}
 dummy=(unsigned*)VirtualAlloc(0,0x10000,MEM_COMMIT,PAGE_EXECUTE_READWRITE); for(int i=0;i<0x4000;i++)dummy[i]=(unsigned)dummy;
 unsigned char*cd=(unsigned char*)dummy+0x8000; cd[0]=0xb0;cd[1]=deadafter;cd[2]=0xc3; if(getenv("INI0"))cd[1]=0; dummy[50]=(unsigned)cd;
 if(getenv("GIVEPOP"))B(0x537bd8)=1;
 D(0x5613f8)=(int)dummy; D(0x53ab64)=(int)dummy;
 f=fopen(av[2],"rb"); static unsigned char dm[40000]; fread(dm,1,40000,f); fclose(f);
 memcpy((void*)0x54f2f4,dm,12000); memcpy((void*)0x548d3c,dm+12057,440); memcpy((void*)0x548d04,dm+12002,55); B(0x5521d5)=dm[12000]; B(0x5521d4)=dm[12001];
 unsigned short cw=0x1332; __asm__("fldcw %0"::"m"(cw));
 char*mode=av[3]; int n=atoi(av[4]); rs=atoi(av[5]); o=ac>6?fopen(av[6],"wb"):0;
 if(!strcmp(mode,"price")) for(int i=0;i<n;i++){ B(0x5610d0)=50+5*rr(11);B(0x55b80d)=2+rr(19); int a=15+rr(46),sp=1+rr(100),wi=1+rr(5),sk=rr(100)+1; int r=call(0x505648,a,sp,wi,1,&sk); printf("%d %d %d %d %d %d %d\n",B(0x5610d0),B(0x55b80d),a,sp,wi,sk,r);}
 if(!strcmp(mode,"capture")) for(int i=0;i<n;i++){int sp=rr(101),so=rr(i%2?300:9000);printf("%d %d %d\n",sp,so,call(0x5055d8,sp,so,0,0,0));}
 if(!strcmp(mode,"econ")) for(int i=0;i<n;i++){ newgame(50,2+rr(19),rr(1<<30)); unsigned c=CR(1);
   for(int k=0;k<6;k++){unsigned s=c+0x90+24*k; int l=rr(12); for(int j=0;j<l;j++){ D(s)++; FL(s+4)=(float)D(s)*(FL(s+8)/5.0f)+FL(s+4)+FL(s+8);} D(s+12)=rr(D(s+16));}
   D(c+0x120)=rr(3000);D(c+0x124)=rr(rr(2)?60:1500);D(c+0x128)=rr(rr(2)?60:900);D(c+0x58)=rr(rr(2)?200:60000);D(c+0x60)=rr(3)?rr(3000):0;W(c+0x5e)=rr(1500);
   int left=D(c+0x124);for(int k=0;k<6;k++){int q=rr(left+1);D(c+0xa4+24*k)=q;left-=q;}D(c+0x130)=left; D(c+0x12c)=D(c+0x128);
   snap(); call(0x501b44,1,0,0,0,0);call(0x5019a4,1,0,0,0,0);call(0x501ca4,1,0,0,0,0);call(0x501fe4,1,0,0,0,0); snap(); }
 if(!strcmp(mode,"battle")) for(int i=0;i<n;i++){ int nc=2+rr(5); newgame(50,nc,rr(1<<30)); int a=1,v=0; for(int j=2;j<=nc;j++) if(B(CR(a)+0x118+0x1c*j))v=j;
   for(int q=1;q<=2;q++){int c=q==1?a:v,g=c; B(GR(g)+16)=c;B(GR(g)+17)=20+rr(20);B(GR(g)+18)=90;B(GR(g)+19)=1+rr(100);B(GR(g)+20)=rr(101);B(GR(g)+21)=rr(3)?70+rr(31):rr(101);B(GR(g)+22)=1+rr(5);B(CR(c)+0x5c)=1;
     int l=rr(20);unsigned s=CR(c)+0xf0;for(int j=0;j<l;j++){D(s)++;FL(s+4)=(float)D(s)*(FL(s+8)/5.0f)+FL(s+4)+FL(s+8);}}
   int na=getenv("NO_TROOPS")?0:1+rr(1500),nv=rr(5)?rr(1500):0; for(int k=1;k<=3;k++){D(CR(a)+0x118+0x1c*v+4*k)=(na+3-k)/3;D(CR(v)+0x118+0x1c*v+4*k)=(nv+3-k)/3;} D(CR(a)+0x128)=na;D(CR(v)+0x128)=nv;
   B(GR(a)+23)=1;B(GR(a)+15)=v;B(CR(a)+0x130+0x1c*v)=a; if(rr(2)){ int g3=v+20,l3=rr(1000)+1; B(GR(g3)+16)=v;B(GR(g3)+17)=20+rr(20);B(GR(g3)+18)=90;B(GR(g3)+19)=1+rr(100);B(GR(g3)+20)=rr(101);B(GR(g3)+21)=rr(3)?70+rr(31):rr(101);B(GR(g3)+22)=1+rr(5);B(GR(g3)+23)=0;B(GR(g3)+15)=a;B(CR(v)+0x5c)=2;B(CR(v)+0x130+0x1c*a)=g3; for(int k=1;k<=3;k++)D(CR(v)+0x118+0x1c*a+4*k)=(l3+3-k)/3; D(CR(v)+0x128)+=l3;}
   if(rr(4)){B(GR(v)+23)=0;B(GR(v)+15)=v;B(CR(v)+0x130+0x1c*v)=v;}
   fwrite(&v,1,4,o);snap(); call(0x502a34,0,0,0,0,0); snap(); }
 if(!strcmp(mode,"trace")){ int w=atoi(av[7]),nc=atoi(av[8]),every=ac>10?atoi(av[10]):1; B(0x537bdc)=atoi(av[9]); int h[4]={0x54524345,w,nc,atoi(av[9])}; fwrite(h,4,4,o);
  for(int i=0;i<n;i++){ newgame(w,nc,rr(1<<30));
   while(1){ int y=B(0x5613e0),q=y%every==0; call(0x4efac0,D(0x537ccc),0,0,0,0); if(q){fwrite(&y,4,1,o);snapmap();} call(0x507f38,0,0,0,0,0); if(q)snapmap(); for(int j=1;j<=nc;j++)W(CR(j)+0x52)=0; call(0x502a34,0,0,0,0,0); if(q)snapmap();
    for(int j=1;j<=nc;j++){call(0x501b44,j,0,0,0,0);call(0x5019a4,j,0,0,0,0);call(0x501ca4,j,0,0,0,0);call(0x501fe4,j,0,0,0,0);} if(q)snapmap(); B(0x5613e0)++; if(alive()==1||B(0x5613e0)==120)break; } } }
 if(!strcmp(mode,"game")) for(int i=0;i<n;i++){ int w=atoi(av[7]),nc=atoi(av[8]); B(0x537bdc)=atoi(av[9]); newgame(w,nc,rr(1<<30)); int amin=9999,amax=0;for(int j=1;j<=nc;j++){int q=W(CR(j)+0x38);if(q<amin)amin=q;if(q>amax)amax=q;}
   int per0[21];for(int j=1;j<=nc;j++)per0[j]=D(CR(j)+0x8c); printf("G %d area %d-%d",i,amin,amax);
   while(1){ call(0x4efac0,D(0x537ccc),0,0,0,0); call(0x507f38,0,0,0,0,0); for(int j=1;j<=nc;j++){W(CR(j)+0x52)=0;} call(0x502a34,0,0,0,0,0); for(int j=1;j<=nc;j++){call(0x501b44,j,0,0,0,0);call(0x5019a4,j,0,0,0,0);call(0x501ca4,j,0,0,0,0);call(0x501fe4,j,0,0,0,0);} B(0x5613e0)++; int y=B(0x5613e0); if(y%20==0||alive()==1){ long pop=0,sol=0,sc=0;int lv=0,ng=0;for(int j=1;j<=nc;j++)if(B(CR(j)+0x54)){unsigned c=CR(j);pop+=D(c+0x120);sc+=D(c+0x124);sol+=D(c+0x128);ng+=B(c+0x5c);for(int k=0;k<6;k++)lv+=D(c+0x90+24*k);} printf(" | y%d alive %d peas %ld sci %ld sol %ld lvl %d gen %d",y,alive(),pop,sc,sol,lv/alive(),ng);} if(alive()==1||y==120)break; }
   for(int j=1;j<=nc;j++)if(B(CR(j)+0x54))printf(" W%d",per0[j]); printf("\n"); }
 if(o)fclose(o); return 0; }
