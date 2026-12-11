// Native hosted frontend. Token parser + structured native assembly generation.
struct H5 {
 struct N {string k,v;vector<N> a;};
 vector<string> t;size_t p=0; string code,data,all;int serial=0;string ret,retType;vector<pair<string,string>> loops;set<string> modules,funcs;vector<pair<string,string>> registrations;int deviceDepth=0;vector<int> computeScopes;map<string,N> gpuFunctions;map<string,vector<pair<string,string>>> gpuStructs;map<string,vector<N>> gpuDefaults;
 bool arm=zl_target().arm; bool mac=zl_target().os=="mac"; bool win=zl_target().os=="windows";
 string sym(string s){return mac?"_"+s:s;} string label(){return "Lz5_"+to_string(serial++);} void e(string s){code+=s+"\n";} void jump(string l){e((arm?"b ":"jmp ")+l);} void zerojump(string l){e(arm?"cbz x0, "+l:"testq %rax,%rax\njz "+l);} void push(){e(arm?"str x0,[sp,#-16]!":"subq $16,%rsp\nmovq %rax,(%rsp)");} void pop(int i){static const char* r[]={"%rdi","%rsi","%rdx","%rcx","%r8","%r9"};e(arm?"ldr x"+to_string(i)+",[sp],#16":"movq (%rsp),"+string(r[i])+"\naddq $16,%rsp");} void call(string n,int count){for(int i=count-1;i>=0;i--)pop(i);e((arm?"bl ":"call ")+sym(n));} void addr(string l){e(arm?(mac?"adrp x0,"+l+"@PAGE\nadd x0,x0,"+l+"@PAGEOFF":"adrp x0,"+l+"\nadd x0,x0,:lo12:"+l):"leaq "+l+"(%rip),%rax");} void str(string s){string l=label();data+=l+":\n.byte ";for(unsigned char c:s)data+=to_string(c)+",";data+="0\n";addr(l);} void env(){e(arm?"ldr x0,[x29,#-8]":"movq -8(%rbp),%rax");} void dev(){e(arm?"ldr x0,[x29,#-16]":"movq -16(%rbp),%rax");} void saveDev(){e(arm?"str x0,[x29,#-16]":"movq %rax,-16(%rbp)");} void imm(int v){e(arm?"mov x0,#"+to_string(v):"movq $"+to_string(v)+",%rax");}
 void lex(string s){regex r(R"ZZ(//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|0[xX][0-9a-fA-F]+|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?|[A-Za-z_][A-Za-z0-9_]*|==|!=|<=|>=|&&|\|\||\+\+|--|\+=|-=|\*=|/=|[^ \t\r])ZZ");for(sregex_iterator i(s.begin(),s.end(),r),end;i!=end;++i){auto x=i->str();if(x.rfind("//",0)&&x.rfind("/*",0))t.push_back(x);}}
 string pk(int i=0){return p+i<t.size()?t[p+i]:"";} bool eat(string x){
    if(x!="\n" && x!=";"){
        if(x==")" || x=="]" || x==","){
            while(pk()=="\n")p++;
        }
    }
    if(pk()!=x)return false;
    p++;
    return true;
} string get(){if(p==t.size())throw runtime_error("Unexpected EOF");return t[p++];} void need(string x){if(!eat(x)){
 string ctx;size_t start=p>20?p-20:0;
 for(size_t i=start;i<t.size()&&i<p+20;i++){
   if(i==p)ctx+=" >>> ";ctx+=(t[i]=="\n"?"\\n":t[i]);if(i==p)ctx+=" <<< ";ctx+=" ";
 }
 throw runtime_error("Expected '"+x+"', got '"+pk()+"'\nNear: "+ctx);
 }} void ws(){while(eat("\n")||eat(";")){} } bool ident(string s){return regex_match(s,regex("[A-Za-z_][A-Za-z0-9_]*"));} string id(){auto s=get();if(!ident(s))throw runtime_error("Expected name, got "+s);return s;} bool type(string s){static set<string> a={"void","int","int64","uint64","uint32","uint16","uint8","float","double","bool","string","char","any","floats","ints"};return a.count(s)||modules.count(s)||s=="array";} 
 N atom(){string s=get();N n;if(s=="(" ){n=expr();need(")");}else if(s=="-"||s=="!"||s=="+"){return {"un",s,{atom()}};}else if(s=="["){n={"array","",{}};ws();if(!eat("]")){while(true){n.a.push_back(expr());ws();if(eat("]"))break;need(",");ws();if(eat("]"))break;}}}else if(s[0]=='\"'||s[0]=='\''){string v;for(size_t i=1;i+1<s.size();i++){char c=s[i];if(c=='\\'&&i+2<s.size()){c=s[++i];if(c=='n')c='\n';else if(c=='t')c='\t';else if(c=='r')c='\r';else if(c!='\\'&&c!='"'&&c!='\'')v+='\\';}v+=c;}n={"str",v,{}};}else if(isdigit((unsigned char)s[0])||(s[0]=='.'&&s.size()>1)){n={"num",s,{}};}else if(ident(s)){n={"var",s,{}};}else {
        string context;
        size_t start = p > 12 ? p - 12 : 0;
        for(size_t i=start;i<t.size() && i<p+12;i++){
            if(i+1==p) context += " >>> ";
            context += t[i];
            if(i+1==p) context += " <<< ";
            context += " ";
        }
        throw runtime_error("Invalid expression: "+s+"\nNear: "+context);
    }
 while(true){if(eat(".")){n={"field",id(),{n}};}else if(eat("(")){N c={"call","",{n}};ws();if(!eat(")")){while(true){if(ident(pk())&&pk(1)=="="){string k=get();get();c.a.push_back(N{"kwarg",k,{expr()}});}else c.a.push_back(expr());ws();if(eat(")"))break;need(",");ws();if(eat(")"))break;}}n=c;}else if(eat("[")){auto x=expr();need("]");n={"index","",{n,x}};}else break;}return n;}
 N binary(int level){static vector<vector<string>> ops={{"||"},{"&&"},{"==","!="},{"<",">","<=",">="},{"+","-"},{"*","/","%"}};if(level==6)return atom();auto n=binary(level+1);while(find(ops[level].begin(),ops[level].end(),pk())!=ops[level].end()){auto op=get();n={"bin",op,{n,binary(level+1)}};}return n;} N expr(){return binary(0);} N block(){ws();need("{");ws();N n={"block","",{}};while(!eat("}")){n.a.push_back(stmt());ws();}return n;}
 N simple(){if(modules.count(pk())&&ident(pk(1))){string m=get(),name=id();N x={"call","",{{"var",m,{}}}};if(eat("=")){if(eat("{"))need("}");else x=expr();}return {"set","",{{"var",name,{}},x}};}string ty;if(type(pk())&&pk(1)!="."&&pk(1)!="(")ty=get();auto n=expr();if(pk()=="="||pk()=="+="||pk()=="-="||pk()=="*="||pk()=="/="){auto op=get();auto val=expr();if(op!="=")val={"bin",op.substr(0,1),{n,val}};return {"set",ty,{n,val}};}if(eat("++"))return {"set",ty,{n,{"bin","+",{n,{"num","1",{}}}}}};if(eat("--"))return {"set",ty,{n,{"bin","-",{n,{"num","1",{}}}}}};if(!ty.empty())return {"set",ty,{n,{ty=="string"||ty=="char"?"str":"num",ty=="string"||ty=="char"?"":"0",{}}}};return {"expr","",{n}};}
 N forin(string var,N iterable,N body){string it="@it"+to_string(serial++),i="@i"+to_string(serial++);
  N itv{"var",it,{}},iv{"var",i,{}},zero{"num","0",{}},one{"num","1",{}},lenf{"var","len",{}},iterf{"var","__iter",{}};
  N init{"set","",{iv,zero}};
  N len{"call","",{lenf,itv}};N cond{"bin","<",{iv,len}};
  N inc{"bin","+",{iv,one}};N step{"set","",{iv,inc}};
  N item{"index","",{itv,iv}};N target{"var",var,{}};N bind{"bind","",{target,item}};
  N inner{"block","",{bind,body}};
  N loop{"for","",{init,cond,step,inner}};
  N mk{"call","",{iterf,iterable}};N setit{"set","",{itv,mk}};
  return N{"block","",{setit,loop}};}
 N stmt(){ws();if(eat("if")){need("(");auto cond=expr();need(")");auto b=block();N n={"if","",{cond,b}};ws();while(eat("elif")){need("(");n.a.push_back(expr());need(")");n.a.push_back(block());ws();}if(eat("else"))n.a.push_back(block());return n;}if(eat("while")){need("(");auto c=expr();need(")");return {"while","",{c,block()}};}if(pk()=="for"||pk()=="parallel"){string loopKind=get();
    bool paren=eat("(");
    if(loopKind=="for"&&ident(pk())&&pk(1)=="in"){string var=get();get();auto it=expr();if(paren)need(")");return forin(var,it,block());}
    if(!paren)need("(");
    while(eat("\n")){}
    auto a=simple();
    while(eat("\n")){}
    need(";");
    while(eat("\n")){}
    auto b=expr();
    while(eat("\n")){}
    need(";");
    while(eat("\n")){}
    auto c=simple();
    while(eat("\n")){}
    need(")");
    return {loopKind,"",{a,b,c,block()}};
}if(eat("return")){if(pk()=="\n"||pk()==";"||pk()=="}")return {"return","",{}};return {"return","",{expr()}};}if(eat("break"))return {"break","",{}};if(eat("continue"))return {"continue","",{}};if(eat("compute")){need("(");auto c=expr();need(")");return {"compute","",{c,block()}};}if(eat("scenario")){need("(");auto x=expr();need(")");ws();need("{");ws();N n={"scenario","",{x}};while(!eat("}")){need("scene");N c={"scene","",{}};if(eat("default"))c.v="default";else c.a.push_back(expr());c.a.push_back(block());n.a.push_back(c);ws();}return n;}if(eat("asm")){need("(");auto x=atom();if(x.k!="str")throw runtime_error("asm requires string");need(")");return {"asm",x.v,{}};}if(eat("unsafe")){auto b=block();b.v="unsafe";return b;}if(eat("const")){auto c=simple();if(c.k!="set"||c.a[0].k!="var")throw runtime_error("const needs a name and a value, e.g. const PI = 3.14");c.k="const";return c;}if(eat("hosted"))return block();if(eat("baremetal")){block();return {"block","",{}};}return simple();}
 N fn(string name,string ty){need("(");N f={"fn",name,{{"type",ty,{}}}};if(!eat(")")){do{string a=get(),param=a,pt="";if(type(a)){pt=a;param=id();}else if(!ident(a))throw runtime_error("Invalid parameter");N n={"param",param,{{"type",pt,{}}}};if(eat("="))n.a.push_back(expr());f.a.push_back(n);}while(eat(","));need(")");}f.a.push_back(block());return f;}
 void listargs(const vector<N>& a,size_t start){call("z5_list",0);for(size_t i=start;i<a.size();i++){push();ex(a[i]);push();call("z5_append",2);}}
 void ex(const N& n){if(natEnabled){auto t=ntype(n);if(!t.empty()){nexpr(n);if(!natStrict)nbox(t);return;}}if(n.k=="num"||n.k=="str"){str(n.v);push();call(n.k=="num"?"z5_number":"z5_text",1);}else if(n.k=="var"){env();push();str(n.v);push();call("z5_get",2);}else if(n.k=="field"){ex(n.a[0]);push();str(n.v);push();call("z5_field",2);}else if(n.k=="array")listargs(n.a,0);else if(n.k=="index"){ex(n.a[0]);push();ex(n.a[1]);push();call("z5_index",2);}else if(n.k=="un"){str(n.v);push();ex(n.a[0]);push();call("z5_un",2);}else if(n.k=="bin"){if(n.v=="&&"||n.v=="||"){string skip=label(),done=label();ex(n.a[0]);push();call("z5_truth",1);if(n.v=="&&")zerojump(skip);else e(arm?"cbnz x0,"+skip:"testq %rax,%rax\njnz "+skip);ex(n.a[1]);push();call("z5_truth",1);push();call("z5_bool",1);jump(done);e(skip+":");imm(n.v=="||");push();call("z5_bool",1);e(done+":");}else{str(n.v);push();ex(n.a[0]);push();ex(n.a[1]);push();dev();push();call("z5_bin",4);}}else if(n.k=="kwarg"){str(n.v);push();ex(n.a[0]);push();call("z5_kwarg",2);}else if(n.k=="call"){auto f=n.a[0];if(f.k=="var"&&!funcs.count(f.v)&&!modules.count(f.v)){env();push();str(f.v);push();listargs(n.a,1);push();call("z5_callname",3);}else if(f.k=="var"){str(f.v);push();listargs(n.a,1);push();call("z5_call",2);}else if(f.k=="field"&&f.a[0].k=="var"&&f.a[0].v=="native"){if(n.a.size()>7)throw runtime_error("native calls support up to six arguments");for(size_t i=1;i<n.a.size();i++){ex(n.a[i]);push();call("z5_asnative",1);push();}call(f.v,n.a.size()-1);push();call("z5_fromint",1);}else if(f.k=="field"){ex(f.a[0]);push();str(f.v);push();listargs(n.a,1);push();call("z5_method",3);}else{ex(f);push();listargs(n.a,1);push();call("z5_callvalue",2);}}else throw runtime_error("Unknown expression "+n.k);}
 void assign(const N& x,const N& v,string ty){if(x.k=="var"&&ty.empty()&&v.k=="bin"&&v.v=="+"&&v.a[0].k=="var"&&v.a[0].v==x.v){env();push();str(x.v);push();ex(v.a[1]);push();dev();push();call("z5_addto",4);return;}if(x.k=="var"){env();push();str(x.v);push();ex(v);if(!ty.empty()&&!modules.count(ty)&&ty!="array"){push();str(ty);push();call("z5_cast",2);}push();call("z5_set",3);}else if(x.k=="field"){ex(x.a[0]);push();str(x.v);push();ex(v);if(!ty.empty()&&!modules.count(ty)&&ty!="array"){push();str(ty);push();call("z5_cast",2);}push();call("z5_setfield",3);}else if(x.k=="index"){ex(x.a[0]);push();ex(x.a[1]);push();ex(v);push();call("z5_setindex",3);}else throw runtime_error("Invalid assignment");}
#include "gpu_parallel.hpp"
#include "safety.hpp"
#include "native.hpp"
 void truth(const N& n,string no){if(natEnabled){auto t=ntype(n);if(natVal(t)){nbool(nexpr(n));zerojump(no);return;}}ex(n);push();call("z5_truth",1);zerojump(no);} bool natStmt(const N& n){if(n.k=="block"||n.k=="break"||n.k=="continue"||n.k=="for"||n.k=="parallel"||n.k=="asm")return true;if(!natEnabled)return false;
  if((n.k=="set"||n.k=="const")&&n.a[0].k=="var"&&natVars.count(n.a[0].v))return true;
  if((n.k=="set"||n.k=="const")&&n.a[0].k=="index"&&n.a[0].a[0].k=="var"&&natArr(ntype(n.a[0].a[0])))return true;
  if((n.k=="if"||n.k=="while")&&!ntype(n.a[0]).empty())return true;
  if(n.k=="return"&&!n.a.empty()&&!ntype(n.a[0]).empty())return true;return false;}
 void st(const N& n){if(!natStmt(n))call("z5_gc",0);if(n.k=="block"){for(auto &x:n.a)st(x);}else if((n.k=="set"||n.k=="const")&&natEnabled&&n.a[0].k=="var"&&natVars.count(n.a[0].v))nassign(n.a[0].v,n.a[1]);else if((n.k=="set"||n.k=="const")&&natEnabled&&n.a[0].k=="index"&&n.a[0].a[0].k=="var"&&natArr(ntype(n.a[0].a[0])))nsetindex(n.a[0],n.a[1]);else if(n.k=="set"||n.k=="const")assign(n.a[0],n.a[1],n.v);else if(n.k=="bind"){env();push();str(n.a[0].v);push();ex(n.a[1]);push();call("z5_bind",3);}else if(n.k=="expr")ex(n.a[0]);else if(n.k=="asm"){if(!arm)e(".intel_syntax noprefix");e(n.v);if(!arm)e(".att_syntax prefix");}else if(n.k=="if"){string done=label();size_t i=0;for(;i+1<n.a.size();i+=2){string no=label();truth(n.a[i],no);st(n.a[i+1]);jump(done);e(no+":");}if(i<n.a.size())st(n.a[i]);e(done+":");}else if(n.k=="while"||n.k=="for"){bool f=n.k=="for";if(f)st(n.a[0]);string start=label(),step=label(),end=label();e(start+":");truth(n.a[f?1:0],end);loops.push_back({step,end});st(n.a[f?3:1]);loops.pop_back();e(step+":");if(f)st(n.a[2]);jump(start);e(end+":");}else if(n.k=="break"||n.k=="continue"){if(loops.empty()||deviceDepth)throw runtime_error("Invalid loop jump");string l;for(auto i=loops.rbegin();i!=loops.rend();i++){l=n.k=="break"?i->second:i->first;if(!l.empty())break;}if(l.empty())throw runtime_error("Invalid continue");jump(l);}else if(n.k=="return"&&natStrict)natReturn(n);else if(n.k=="return"){if(n.a.empty())call("z5_nil",0);else {ex(n.a[0]);if(!retType.empty()&&retType!="void"&&!modules.count(retType)&&retType!="array"){push();str(retType);push();call("z5_cast",2);}}jump(ret);}else if(n.k=="parallel")parallelGPU(n);else if(n.k=="compute"){if(deviceDepth)throw runtime_error("Nested compute not supported");ex(n.a[0]);push();call("z5_select",1);saveDev();deviceDepth++;st(n.a[1]);deviceDepth--;imm(0);saveDev();}else if(n.k=="scenario"){string key="@scenario"+to_string(serial++),done=label();assign({"var",key,{}},n.a[0],"");loops.push_back({"",done});bool def=false;for(size_t i=1;i<n.a.size();i++){auto c=n.a[i];if(def)throw runtime_error("Default must be last");string no=label();if(c.v!="default")truth({"bin","==",{{"var",key,{}},c.a[0]}},no);else def=true;st(c.a.back());jump(done);e(no+":");}loops.pop_back();e(done+":");}else throw runtime_error("Unknown statement "+n.k);}
 void prologue(string name){e(name+":");string fr=to_string(32+natFrame);e(arm?"stp x29,x30,[sp,#-16]!\nmov x29,sp\nsub sp,sp,#"+fr:"pushq %rbp\nmovq %rsp,%rbp\nsubq $"+fr+",%rsp");natZero();} void epilogue(){e(arm?"mov sp,x29\nldp x29,x30,[sp],#16\nret":"leave\nret");} void saveEnv(){e(arm?"str x0,[x29,#-8]":"movq %rax,-8(%rbp)");}
 void genfn(const N& f,string name){code.clear();{vector<N> ps(f.a.begin()+1,f.a.end()-1);natBegin(f.a.back(),ps,false);}string l=label();registrations.push_back({name,l});prologue(l);e(arm?"str x0,[x29,#-24]\nstr x1,[x29,#-32]":"movq %rdi,-24(%rbp)\nmovq %rsi,-32(%rbp)");call("z5_frame_enter",0);call("z5_env",0);saveEnv();imm(0);saveDev();int maxArgs=0;for(size_t i=1;i+1<f.a.size();i++)if(f.a[i].v!="self")maxArgs++;e(arm?"ldr x0,[x29,#-32]":"movq -32(%rbp),%rax");push();imm(maxArgs);push();call("z5_checkargs",2);int index=0;for(size_t i=1;i+1<f.a.size();i++){auto a=f.a[i];env();push();str(a.v);push();if(a.v=="self"){e(arm?"ldr x0,[x29,#-24]":"movq -24(%rbp),%rax");}else{e(arm?"ldr x0,[x29,#-32]":"movq -32(%rbp),%rax");push();imm(index++);push();call("z5_arg",2);if(a.a.size()>1){string has=label();e(arm?"cbnz x0,"+has:"testq %rax,%rax\njnz "+has);ex(a.a[1]);e(has+":");}push();call("z5_required",1);if(!a.a[0].v.empty()&&!modules.count(a.a[0].v)&&a.a[0].v!="array"){push();str(a.a[0].v);push();call("z5_cast",2);}}push();call("z5_set",3);}for(size_t i=1;i+1<f.a.size();i++){auto& pv=f.a[i].v;if(natEnabled&&natVars.count(pv)){env();push();str(pv);push();call("z5_get",2);nunbox(natVars[pv]);nstore(pv);}}ret=label();retType=f.a[0].v;st(f.a.back());call("z5_nil",0);e(ret+":");natFreeOwned();push();env();push();call("z5_dropenv",1);call("z5_frame_leave",0);pop(0);if(!arm)e("movq %rdi,%rax");epilogue();all+=code;}
 void loadfile(fs::path path){lex(expand_source(path));
 vector<string> clean; vector<string> nesting;
 for(const auto& token:t){
   if(token=="\n" && !nesting.empty() && (nesting.back()=="("||nesting.back()=="["))continue;
   clean.push_back(token);
   if(token=="("||token=="["||token=="{")nesting.push_back(token);
   else if(token==")"||token=="]"||token=="}"){
     string expected=token==")"?"(":token=="]"?"[":"{";
     if(!nesting.empty()&&nesting.back()==expected)nesting.pop_back();
   }
 }
 t.swap(clean);ws();vector<pair<N,string>> fs;N main={"block","",{}};while(!pk().empty()){if(eat("_struct")){string m=id();if(!modules.insert(m).second)throw runtime_error("Duplicate struct");ws();need("{");ws();N body={"block","",{}};while(!eat("}")){string ty=get(),name=id();gpuStructs[m].push_back({name,ty});if(!type(ty)||ty=="void")throw runtime_error("Invalid field type");N value={ty=="string"||ty=="char"?"str":"num",ty=="string"||ty=="char"?"":"0",{}};if(modules.count(ty)){
        value={"call","",{{"var",ty,{}}}};
    }else if(ty=="array"){
        value={"array","",{}};
    }
    if(eat("="))value=expr();
    gpuDefaults[m].push_back(value);string fieldType=modules.count(ty)||ty=="array"?"":ty;
    body.a.push_back({"set",fieldType,{{"field",name,{{"var","self",{}}}},value}});ws();}fs.push_back({N{"fn","__construct__",{{"type","void",{}},{"param","self",{{"type","",{}}}},body}},m+".__construct__"});}else if(eat("module")){string m=id();if(!modules.insert(m).second)throw runtime_error("Duplicate module "+m);ws();need("{");ws();bool ctor=false;while(!eat("}")){string ty=get(),n=ty;if(ty!="__construct__"){if(!type(ty))throw runtime_error("Expected method type");n=id();}else{ty="void";ctor=true;}fs.push_back({fn(n,ty),m+"."+n});ws();}if(!ctor)fs.push_back({N{"fn","__construct__",{{"type","void",{}},{"param","self",{{"type","",{}}}},{"block","",{}}}},m+".__construct__"});}else if(type(pk())&&ident(pk(1))&&pk(2)=="("){string ty=get(),n=id();fs.push_back({fn(n,ty),n});}else main.a.push_back(stmt());ws();}for(auto &f:fs)if(f.second.find('.')==string::npos)gpuFunctions[f.second]=f.first;trustPass(fs,main);safeCheck(fs,main);natFindFunctions(fs);
 for(auto &f:fs)if(natFns.count(f.second))genNative(f.first,f.second);
 for(auto &f:fs){if(!natFns.count(f.second)){genfn(f.first,f.second);continue;}
  N w=f.first;N callN{"call","",{N{"var",f.second,{}}}};for(size_t i=1;i+1<w.a.size();i++)callN.a.push_back(N{"var",w.a[i].v,{}});
  N body{"block","",{}};if(natRet[f.second]=="void")body.a.push_back(N{"expr","",{callN}});else body.a.push_back(N{"return","",{callN}});
  w.a.back()=body;genfn(w,f.second);}code.clear();natBegin(main,{},false,true);e(".globl "+sym("main"));prologue(sym("main"));call("z5_setargs",0);call("z5_frame_enter",0);call("z5_env",0);saveEnv();imm(0);saveDev();for(auto &r:registrations){str(r.first);push();addr(r.second);push();call("z5_register",2);}for(auto&m:modules){str(m);push();call("z5_module",1);}ret=label();retType="";st(main);e(ret+":");natFreeOwned();imm(0);epilogue();all+=code;}
 string finish(){return ".text\n"+all+natTraps()+(mac?".section __TEXT,__const\n":".section .rodata\n")+data+(mac||arm?"":".section .note.GNU-stack,\"\",@progbits\n");}
};

