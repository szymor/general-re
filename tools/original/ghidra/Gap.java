import ghidra.app.script.GhidraScript; import ghidra.program.model.listing.*; import ghidra.program.model.address.*; import ghidra.program.model.symbol.*;
import java.nio.file.*;
public class Gap extends GhidraScript{ public void run()throws Exception{ int n=0;
 for(String l:Files.readAllLines(Paths.get(getScriptArgs()[0]))){Address a=toAddr(Long.parseLong(l.split(" ")[0],16)); if(getFunctionAt(a)==null){disassemble(a);if(createFunction(a,null)!=null){n++;println("NEW "+a+" "+l.split(" ")[1]);}}}
 // prologue scan in gaps: push ebp; mov ebp,esp
 byte[] p={0x55,(byte)0x8b,(byte)0xec};Address a=toAddr(0x4ed000L),e=toAddr(0x535778L);
 while((a=currentProgram.getMemory().findBytes(a,e,p,null,true,monitor))!=null){ if(getFunctionContaining(a)==null){disassemble(a);Function f=createFunction(a,null);if(f!=null){n++;println("NEW "+a+" prologue "+f.getBody().getNumAddresses());}} a=a.add(1);}
 println("created "+n);}}
