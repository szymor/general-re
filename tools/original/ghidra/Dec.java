import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.util.*; import java.util.concurrent.*; import java.io.*;
public class Dec extends GhidraScript {
  public void run() throws Exception {
    String[] a=getScriptArgs(); long lo=Long.parseLong(a[0],16),hi=Long.parseLong(a[1],16);
    List<Function> fs=new ArrayList<>();
    for(Function f:currentProgram.getFunctionManager().getFunctions(true)){long o=f.getEntryPoint().getOffset();if(o>=lo&&o<hi)fs.add(f);}
    ExecutorService ex=Executors.newFixedThreadPool(4);
    ConcurrentLinkedQueue<DecompInterface> pool=new ConcurrentLinkedQueue<>();
    for(int i=0;i<4;i++){DecompInterface d=new DecompInterface();d.openProgram(currentProgram);pool.add(d);}
    List<Future<String>> r=new ArrayList<>();
    for(Function f:fs) r.add(ex.submit(()->{DecompInterface d=pool.poll();try{DecompileResults x=d.decompileFunction(f,15,null);
      return "\n//@@ "+f.getEntryPoint()+" size="+f.getBody().getNumAddresses()+"\n"+(x.getDecompiledFunction()==null?"// FAILED "+x.getErrorMessage():x.getDecompiledFunction().getC());}finally{pool.add(d);}}));
    PrintWriter w=new PrintWriter(a[2]);int bad=0;for(Future<String> q:r){String s=q.get();if(s.contains("// FAILED"))bad++;w.print(s);}w.close();ex.shutdown();
    for(DecompInterface d:pool)d.dispose();
    println("functions "+fs.size()+" failed "+bad);
  }
}
