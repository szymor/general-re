import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*; import ghidra.program.model.data.*; import ghidra.program.model.symbol.*; import ghidra.program.model.address.*;
public class Fix extends GhidraScript {
  Function f(long a,String n)throws Exception{Address x=toAddr(a);Function f=getFunctionAt(x);if(f==null){disassemble(x);f=createFunction(x,n);}if(f!=null)f.setName(n,SourceType.USER_DEFINED);else println("NOFUNC "+n);return f;}
  void arr(long a,String n,int sz,int cnt)throws Exception{
    StructureDataType s=new StructureDataType(n+"Rec",sz);DataType t=currentProgram.getDataTypeManager().addDataType(s,null);
    Address x=toAddr(a);clearListing(x,x.add((long)sz*cnt-1));
    for(Symbol y:currentProgram.getSymbolTable().getSymbols(new AddressSet(x,x.add((long)sz*cnt-1)),SymbolType.LABEL,true))y.delete();
    createData(x,new ArrayDataType(t,cnt,sz));createLabel(x,n,true,SourceType.USER_DEFINED);}
  public void run()throws Exception{
    long[][] in={{0x4035d8},{0x40304c},{0x403058},{0x40301c},{0x403028}};
    String[] nn={"RandomF","Round","Trunc","fpu_x","Frac"};
    for(int i=0;i<nn.length;i++){if(i==3)continue;Function g=f(in[i][0],nn[i]);if(g!=null&&i!=0)g.setInline(true);}
    Function r=getFunctionAt(toAddr(0x4035d8));r.setCustomVariableStorage(false);r.setInline(true);
    Object[][] nm={{0x4035bcL,"Random"},{0x404cd8L,"LStrArrayClr"},{0x404d08L,"LStrAsg"},{0x404cb4L,"LStrClr"},{0x404f28L,"LStrFromStr"},{0x404d4cL,"LStrLAsg"},{0x405044L,"LStrCatN"},{0x40aa90L,"Format"},{0x403404L,"PStrNCat"},{0x403434L,"PStrCpy"},{0x409918L,"IntToStr"},{0x4061e0L,"DynArraySetLength"},{0x4061ecL,"DynArrayClear"},{0x4ae094L,"LangStr"},{0x4332a8L,"ShowMessage"},{0x40359cL,"FillChar"},{0x42d22cL,"MinInt"},{0x42d234L,"MinExt"},{0x402cd8L,"Move"}};
    for(Object[] o:nm)f((Long)o[0],(String)o[1]);
    arr(0x55b810L,"C",0x370,20);arr(0x55fcd4L,"G",0x19,200);
    for(long a=0x537d30L;a<0x5385d8L;a+=4){long v=getInt(toAddr(a))&0xffffffffL;if(v<0x401000L||v>=0x562000L)continue;Address x=toAddr(a);
      Data d=getDataAt(x);if(d==null||!d.isPointer()){clearListing(x,x.add(3));d=createData(x,new PointerDataType());}
      MutabilitySettingsDefinition.DEF.setChoice(d,MutabilitySettingsDefinition.CONSTANT);}
  }
}
