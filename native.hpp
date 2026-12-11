// Included inside H5. "C++ style" fast path: variables whose type is known (int, float, bool, floats, ints)
// live unboxed in stack slots and compile to plain machine instructions. Fully typed functions become native
// functions. Everything else keeps the dynamic path, so old programs behave the same.
// Safety stays: integer overflow, division by zero and array bounds stop the program.
// Arrays follow Rust-like ownership: an array made in a function (floats(n), ints(n), copy(a)) and only used
// there is freed automatically when the function ends; parameters are borrowed; `return a` moves it out.
map<string,string> natVars;map<string,int> natSlot;int natFrame=0;bool natEnabled=false,natStrict=false;
map<string,const N*> natFns;map<string,string> natRet;string natRetType,natRetLabel;set<string> natOwned;

static string natOf(const string& t){
 if(t=="int"||t=="int64"||t=="uint64"||t=="uint32"||t=="uint16"||t=="uint8")return "int";
 if(t=="float"||t=="double")return "float";if(t=="bool")return "bool";if(t=="floats"||t=="ints")return t;return "";}
static bool natVal(const string& t){return t=="int"||t=="float"||t=="bool";}
static bool natArr(const string& t){return t=="floats"||t=="ints";}
static bool natAny(const string& t){return natVal(t)||natArr(t);}
static bool hasKind(const N& n,const set<string>& ks){if(ks.count(n.k))return true;for(auto& x:n.a)if(hasKind(x,ks))return true;return false;}
static bool isIntLike(const string& t){return t=="int"||t=="bool";}
bool natUserFn(const string& f){return natFns.count(f)>0;}

// ---- type of an expression if it can run natively ("" = dynamic) ----
string ntype(const N& n){
 if(n.k=="num"){if(n.v.rfind("0x",0)==0||n.v.rfind("0X",0)==0)return "int";if(n.v.find_first_of(".eE")!=string::npos)return "float";
  try{size_t u=0;stoll(n.v,&u);return u==n.v.size()?"int":"";}catch(...){return "";}}
 if(n.k=="var"){auto i=natVars.find(n.v);if(i!=natVars.end())return i->second;if(n.v=="true"||n.v=="false")return "bool";return "";}
 if(n.k=="un"){auto t=ntype(n.a[0]);if(!natVal(t))return "";if(n.v=="!")return "bool";return t=="bool"?"int":t;}
 if(n.k=="bin"){auto a=ntype(n.a[0]),b=ntype(n.a[1]);if(!natVal(a)||!natVal(b))return "";const string& o=n.v;
  if(o=="&&"||o=="||"||o=="=="||o=="!="||o=="<"||o==">"||o=="<="||o==">=")return "bool";
  if(o=="+"||o=="-"||o=="*"||o=="/"||o=="%")return a=="float"||b=="float"?"float":"int";return "";}
 if(n.k=="index"){if(n.a[0].k!="var")return "";auto b=ntype(n.a[0]);if(!natArr(b)||!isIntLike(ntype(n.a[1])))return "";return b=="floats"?"float":"int";}
 if(n.k=="call"&&n.a[0].k=="var"){const string& f=n.a[0].v;size_t argc=n.a.size()-1;
  if(!natUserFn(f)){
   if((f=="int"||f=="float"||f=="bool"||f=="double")&&argc==1){if(!natVal(ntype(n.a[1])))return "";return f=="double"?"float":f;}
   if((f=="floats"||f=="ints")&&argc==1)return isIntLike(ntype(n.a[1]))?f:"";
   if(f=="copy"&&argc==1&&n.a[1].k=="var"){auto t=ntype(n.a[1]);return natArr(t)?t:"";}
   if(f=="len"&&argc==1&&n.a[1].k=="var")return natArr(ntype(n.a[1]))?"int":"";
   if((f=="exp"||f=="ln"||f=="sqrt"||f=="tanh"||f=="floor")&&argc==1)return natVal(ntype(n.a[1]))?"float":"";
   if(f=="abs"&&argc==1){auto t=ntype(n.a[1]);return t=="float"?"float":isIntLike(t)?"int":"";}
   if((f=="rand"||f=="randn")&&argc==0)return "float";
   if(f=="seed"&&argc==1)return isIntLike(ntype(n.a[1]))?"void":"";
   return "";}
  auto& fn=*natFns.at(f);if(argc!=fn.a.size()-2)return "";
  for(size_t k=1;k<n.a.size();k++){auto at=ntype(n.a[k]),pt=natOf(fn.a[k].a[0].v);
   if(natArr(pt)){if(at!=pt||(n.a[k].k!="var"&&n.a[k].k!="call"))return "";continue;}
   if(!natVal(at)||(pt!="float"&&at=="float"))return "";}
  return natRet.at(f);}
 return "";
}
// ---- which variables of a function can be native ----
void natCollect(const N& n,vector<const N*>& sets,set<string>& dyn){
 if((n.k=="set"||n.k=="const")&&n.a[0].k=="var")sets.push_back(&n);
 if(n.k=="bind")dyn.insert(n.a[0].v);
 for(auto& x:n.a)natCollect(x,sets,dyn);}
static int rank(const string& t){return t=="bool"?1:t=="int"?2:t=="float"?3:0;}
// strict: every assignment must be native (used for fully native functions)
bool natInfer(const N& body,const vector<N>& params,bool strict){
 natVars.clear();vector<const N*> sets;set<string> dyn,declared;natCollect(body,sets,dyn);
 for(auto& p:params){auto t=natOf(p.a[0].v);if(t.empty())dyn.insert(p.v);else{natVars[p.v]=t;declared.insert(p.v);}}
 for(auto s:sets){auto& v=s->a[0].v;if(dyn.count(v)||declared.count(v))continue;if(!s->v.empty()){auto t=natOf(s->v);if(t.empty())dyn.insert(v);else{natVars[v]=t;declared.insert(v);}}}
 for(auto s:sets){auto& v=s->a[0].v;if(!dyn.count(v)&&!natVars.count(v))natVars[v]="?";}
 for(auto& d:dyn)natVars.erase(d);
 for(bool changed=true;changed;){changed=false;
  for(auto s:sets){auto& v=s->a[0].v;if(!natVars.count(v))continue;auto t=ntype(s->a[1]);auto cur=natVars[v];
   if(declared.count(v)){if(strict&&(natArr(cur)?t!=cur:(!natVal(t)||(cur!="float"&&t=="float"))))return false;continue;}
   if(!natAny(t)){if(strict)return false;natVars.erase(v);changed=true;continue;}
   if(cur=="?"){natVars[v]=t;changed=true;continue;}
   if(natArr(t)||natArr(cur)){if(t!=cur){if(strict)return false;natVars.erase(v);changed=true;}continue;}
   if(rank(t)>rank(cur)){natVars[v]=t;changed=true;}}}
 for(auto i=natVars.begin();i!=natVars.end();)if(i->second=="?")i=natVars.erase(i);else ++i;
 return true;
}
bool natStmtOK(const N& n){
 const string& k=n.k;
 if(k=="block"){if(n.v=="unsafe")return false;for(auto& x:n.a)if(!natStmtOK(x))return false;return true;}
 if(k=="set"||k=="const"){auto t=ntype(n.a[1]);
  if(n.a[0].k=="index"){auto& b=n.a[0].a[0];if(b.k!="var"||!natArr(ntype(b))||!isIntLike(ntype(n.a[0].a[1]))||!natVal(t))return false;return !(ntype(b)=="ints"&&t=="float");}
  if(n.a[0].k!="var"||!natVars.count(n.a[0].v))return false;auto vt=natVars[n.a[0].v];
  if(natArr(vt))return t==vt;return natVal(t)&&!(vt!="float"&&t=="float");}
 if(k=="expr")return !ntype(n.a[0]).empty();
 if(k=="if"){size_t i=0;for(;i+1<n.a.size();i+=2)if(!natVal(ntype(n.a[i]))||!natStmtOK(n.a[i+1]))return false;return i>=n.a.size()||natStmtOK(n.a[i]);}
 if(k=="while")return natVal(ntype(n.a[0]))&&natStmtOK(n.a[1]);
 if(k=="for")return natStmtOK(n.a[0])&&natVal(ntype(n.a[1]))&&natStmtOK(n.a[2])&&natStmtOK(n.a[3]);
 if(k=="return"){if(n.a.empty())return natRetType=="void";auto t=ntype(n.a[0]);if(natArr(natRetType))return t==natRetType;return natRetType!="void"&&natVal(t)&&!(natRetType!="float"&&t=="float");}
 return k=="break"||k=="continue";
}
// ---- ownership: which array variables does this function own (and must free)? ----
void natUses(const N& n,bool borrow,set<string>& escaped,set<string>& fresh_ok){
 if(n.k=="var"){if(natArr(ntype(n))&&!borrow)escaped.insert(n.v);return;}
 if(n.k=="index"){natUses(n.a[0],true,escaped,fresh_ok);natUses(n.a[1],false,escaped,fresh_ok);return;}
 if(n.k=="call"&&n.a[0].k=="var"){const string& f=n.a[0].v;
  if(!natUserFn(f)&&(f=="len"||f=="copy")){for(size_t i=1;i<n.a.size();i++)natUses(n.a[i],true,escaped,fresh_ok);return;}
  if(natUserFn(f)&&ntype(n).size()){auto& fn=*natFns.at(f);for(size_t i=1;i<n.a.size();i++)natUses(n.a[i],natArr(natOf(fn.a[i].a[0].v)),escaped,fresh_ok);return;}}
 if(n.k=="set"||n.k=="const"){if(n.a[0].k=="var"){if(natArr(ntype(n.a[0]))){auto t=n.a[1];bool fresh=t.k=="call"&&t.a[0].k=="var"&&natArr(ntype(t));if(!fresh)fresh_ok.erase(n.a[0].v);}}
  else natUses(n.a[0],false,escaped,fresh_ok);
  natUses(n.a[1],false,escaped,fresh_ok);return;}
 if(n.k=="return"&&natStrict&&!n.a.empty()&&n.a[0].k=="var"&&natArr(ntype(n.a[0])))return;
 for(auto& x:n.a)natUses(x,false,escaped,fresh_ok);
}
void natOwnership(const N& body,const vector<N>& params){
 natOwned.clear();set<string> escaped,fresh;for(auto& v:natVars)if(natArr(v.second))fresh.insert(v.first);
 for(auto& p:params)fresh.erase(p.v);
 natUses(body,false,escaped,fresh);
 for(auto& v:fresh)if(!escaped.count(v))natOwned.insert(v);
}
void natCheckReturns(const N& n,const string& fname){
 if(n.k=="return"&&!n.a.empty()&&natArr(natRetType)){auto& r=n.a[0];
  bool fresh=r.k=="call"&&r.a[0].k=="var";
  if(!fresh&&!(r.k=="var"&&natOwned.count(r.v)))throw runtime_error("ownership error in "+fname+"(): only an array made inside the function can be returned (a borrowed array cannot be given away; return copy(...) instead)");}
 for(auto& x:n.a)natCheckReturns(x,fname);
}
// find functions that can be fully native (fixpoint, so recursion works)
void natFindFunctions(const vector<pair<N,string>>& fs){
 natFns.clear();natRet.clear();
 for(auto& f:fs){auto& fn=f.first;if(f.second.find('.')!=string::npos||modules.count(f.second))continue;
  auto rt=fn.a[0].v=="void"?string("void"):natOf(fn.a[0].v);if(rt.empty())continue;bool ok=true;
  for(size_t i=1;i+1<fn.a.size();i++)if(natOf(fn.a[i].a[0].v).empty()||fn.a[i].a.size()>1)ok=false;
  if(ok&&!hasKind(fn.a.back(),{"compute","parallel","asm","scenario","bind"})){natFns[f.second]=&fn;natRet[f.second]=rt;}}
 for(bool changed=true;changed;){changed=false;
  for(auto i=natFns.begin();i!=natFns.end();){auto& fn=*i->second;vector<N> ps(fn.a.begin()+1,fn.a.end()-1);natRetType=natRet[i->first];natStrict=true;
   bool ok=natInfer(fn.a.back(),ps,true)&&natStmtOK(fn.a.back());natStrict=false;
   if(!ok){natRet.erase(i->first);i=natFns.erase(i);changed=true;}else ++i;}}
 natVars.clear();
}
// per function setup: decides native variables, owned arrays and stack slots

void natBegin(const N& body,const vector<N>& params,bool strict,bool isMain=false){
 natStrict=strict;natEnabled=!hasKind(body,{"compute","parallel"});natSlot.clear();natFrame=0;natOwned.clear();
 if(!natEnabled){natVars.clear();return;}
 natInfer(body,params,strict);natOwnership(body,params);
 if(isMain)for(auto& v:natShared){natVars.erase(v);natOwned.erase(v);}int k=0;for(auto& v:natVars)natSlot[v.first]=40+8*(k++);natFrame=(8*k+15)/16*16;
}
void natZero(){for(auto& s:natSlot)e(arm?"sub x9,x29,#"+to_string(s.second)+"\nstr xzr,[x9]":"movq $0,-"+to_string(s.second)+"(%rbp)");}
// free owned arrays (at the end of a function); keeps the return value in rax / x0
void natFreeOwned(){if(natOwned.empty())return;push();for(auto& v:natOwned){nload(v);push();call("z5_arr_free",1);}e(arm?"ldr x0,[sp],#16":"movq (%rsp),%rax\naddq $16,%rsp");}
// ---- tiny emit helpers ----
void nload(const string& v){int o=natSlot.at(v);e(arm?"sub x9,x29,#"+to_string(o)+"\nldr x0,[x9]":"movq -"+to_string(o)+"(%rbp),%rax");}
void nstore(const string& v){int o=natSlot.at(v);e(arm?"sub x9,x29,#"+to_string(o)+"\nstr x0,[x9]":"movq %rax,-"+to_string(o)+"(%rbp)");}
void nimm(long long v){if(!arm){e("movabsq $"+to_string(v)+",%rax");return;}unsigned long long u=v;e("movz x0,#"+to_string(u&65535));for(int i=1;i<4;i++)if((u>>(16*i))&65535)e("movk x0,#"+to_string((u>>(16*i))&65535)+",lsl #"+to_string(16*i));}
void ntofloat(){e(arm?"scvtf d0,x0\nfmov x0,d0":"cvtsi2sdq %rax,%xmm0\nmovq %xmm0,%rax");}
void nconv(const string& from,const string& to){if(to=="float"&&from!="float")ntofloat();else if(to=="int"&&from=="float")e(arm?"fmov d0,x0\nfcvtzs x0,d0":"movq %rax,%xmm0\ncvttsd2siq %xmm0,%rax");else if(to=="bool"&&from!="bool")nbool(from);}
void nbool(const string& t){if(t=="float")e(arm?"and x0,x0,#0x7fffffffffffffff":"btrq $63,%rax");e(arm?"cmp x0,#0\ncset x0,ne":"testq %rax,%rax\nsetne %al\nmovzbq %al,%rax");}
void npop2(bool fl){if(fl)e(arm?"fmov d1,x0\nldr x1,[sp],#16\nfmov d0,x1":"movq %rax,%xmm1\nmovq (%rsp),%xmm0\naddq $16,%rsp");else e(arm?"ldr x1,[sp],#16":"movq %rax,%rcx\nmovq (%rsp),%rax\naddq $16,%rsp");}
void ncallf(const string& f){e(arm?"fmov d0,x0\nbl "+sym(f)+"\nfmov x0,d0":"movq %rax,%xmm0\ncall "+sym(f)+"\nmovq %xmm0,%rax");}
// array element address: index on the stack top, array pointer in rax -> element address in rdx / x2 (with bounds check)
// faster form: index already in rax / x0, array variable v -> element address in rdx / x2
void naddrv(const string& v){string ok=label();int o=natSlot.at(v);
 if(arm)e("mov x1,x0\nsub x9,x29,#"+to_string(o)+"\nldr x2,[x9]\ncbz x2,Lz5_trap_null\nldr x3,[x2]\ncmp x1,x3\nb.lo "+ok+"\nmov x0,x1\nmov x1,x3\nmov x9,sp\nand sp,x9,#-16\nbl "+sym("z5_arr_bounds")+"\n"+ok+":\nadd x2,x2,#16\nadd x2,x2,x1,lsl #3");
 else e("movq %rax,%rcx\nmovq -"+to_string(o)+"(%rbp),%rdx\ntestq %rdx,%rdx\njz Lz5_trap_null\ncmpq (%rdx),%rcx\njb "+ok+"\nmovq %rcx,%rdi\nmovq (%rdx),%rsi\nandq $-16,%rsp\ncall "+sym("z5_arr_bounds")+"\n"+ok+":\nleaq 16(%rdx,%rcx,8),%rdx");}
void naddr(){string ok=label();
 if(arm)e("mov x2,x0\nldr x1,[sp],#16\ncbz x2,Lz5_trap_null\nldr x3,[x2]\ncmp x1,x3\nb.lo "+ok+"\nmov x0,x1\nmov x1,x3\nmov x9,sp\nand sp,x9,#-16\nbl "+sym("z5_arr_bounds")+"\n"+ok+":\nadd x2,x2,#16\nadd x2,x2,x1,lsl #3");
 else e("movq %rax,%rdx\nmovq (%rsp),%rcx\naddq $16,%rsp\ntestq %rdx,%rdx\njz Lz5_trap_null\ncmpq (%rdx),%rcx\njb "+ok+"\nmovq %rcx,%rdi\nmovq (%rdx),%rsi\nandq $-16,%rsp\ncall "+sym("z5_arr_bounds")+"\n"+ok+":\nleaq 16(%rdx,%rcx,8),%rdx");}
// ---- native expression: value ends in rax / x0 (floats as raw bits, arrays as pointers) ----
string nexpr(const N& n){
 string t=ntype(n);
 if(n.k=="num"){if(t=="float"){double d=stod(n.v);long long b;memcpy(&b,&d,8);nimm(b);}else nimm(stoll(n.v,nullptr,0));return t;}
 if(n.k=="var"){if(natVars.count(n.v))nload(n.v);else nimm(n.v=="true");return t;}
 if(n.k=="un"){auto a=nexpr(n.a[0]);
  if(n.v=="!"){nbool(a);e(arm?"eor x0,x0,#1":"xorq $1,%rax");}
  else if(n.v=="-"){if(a=="float")e(arm?"fmov d0,x0\nfneg d0,d0\nfmov x0,d0":"btcq $63,%rax");else e(arm?"negs x0,x0\nb.vs Lz5_trap_ovf":"negq %rax\njo Lz5_trap_ovf");}
  return t;}
 if(n.k=="index"){nconv(nexpr(n.a[1]),"int");naddrv(n.a[0].v);e(arm?"ldr x0,[x2]":"movq (%rdx),%rax");return t;}
 if(n.k=="bin"){const string& o=n.v;
  if(o=="&&"||o=="||"){string skip=label();nbool(nexpr(n.a[0]));
   if(o=="&&")e(arm?"cbz x0,"+skip:"testq %rax,%rax\njz "+skip);else e(arm?"cbnz x0,"+skip:"testq %rax,%rax\njnz "+skip);
   nbool(nexpr(n.a[1]));e(skip+":");return t;}
  auto lt=ntype(n.a[0]),rt=ntype(n.a[1]);bool fl=lt=="float"||rt=="float";
  const N& rb=n.a[1];bool quick=(rb.k=="var"&&natVars.count(rb.v)&&(fl?rt=="float":rt!="float"))||(rb.k=="num"&&(fl?rt=="float":rt!="float"));
  if(quick){nconv(nexpr(n.a[0]),fl?"float":"int");
   if(arm){e("mov x1,x0");nexpr(rb);if(fl)e("fmov d1,x0\nfmov d0,x1");}
   else{if(rb.k=="var")e("movq -"+to_string(natSlot.at(rb.v))+"(%rbp),%rcx");else{e("movq %rax,%rdx");nexpr(rb);e("movq %rax,%rcx\nmovq %rdx,%rax");}
    if(fl)e("movq %rax,%xmm0\nmovq %rcx,%xmm1");}}
  else{nconv(nexpr(n.a[0]),fl?"float":"int");push();nconv(nexpr(n.a[1]),fl?"float":"int");npop2(fl);}
  bool cmp=o=="=="||o=="!="||o=="<"||o==">"||o=="<="||o==">=";
  if(fl&&cmp){if(arm){e("fcmp d0,d1");map<string,string> c={{"<","mi"},{"<=","ls"},{">","gt"},{">=","ge"},{"==","eq"},{"!=","ne"}};e("cset x0,"+c[o]);}
   else{if(o=="<")e("ucomisd %xmm0,%xmm1\nseta %al");else if(o=="<=")e("ucomisd %xmm0,%xmm1\nsetae %al");else if(o==">")e("ucomisd %xmm1,%xmm0\nseta %al");else if(o==">=")e("ucomisd %xmm1,%xmm0\nsetae %al");
    else if(o=="==")e("ucomisd %xmm1,%xmm0\nsete %al\nsetnp %cl\nandb %cl,%al");else e("ucomisd %xmm1,%xmm0\nsetne %al\nsetp %cl\norb %cl,%al");e("movzbq %al,%rax");}
   return t;}
  if(cmp){map<string,string> c={{"<","l"},{"<=","le"},{">","g"},{">=","ge"},{"==","e"},{"!=","ne"}},ca={{"<","lt"},{"<=","le"},{">","gt"},{">=","ge"},{"==","eq"},{"!=","ne"}};
   e(arm?"cmp x1,x0\ncset x0,"+ca[o]:"cmpq %rcx,%rax\nset"+c[o]+" %al\nmovzbq %al,%rax");return t;}
  if(fl){if(o=="%"){e(arm?"bl "+sym("fmod"):"call "+sym("fmod"));}
   else{map<string,string> x={{"+","addsd"},{"-","subsd"},{"*","mulsd"},{"/","divsd"}},y={{"+","fadd"},{"-","fsub"},{"*","fmul"},{"/","fdiv"}};e(arm?y[o]+" d0,d0,d1":x[o]+" %xmm1,%xmm0");}
   e(arm?"fmov x0,d0":"movq %xmm0,%rax");return t;}
  if(o=="+")e(arm?"adds x0,x1,x0\nb.vs Lz5_trap_ovf":"addq %rcx,%rax\njo Lz5_trap_ovf");
  else if(o=="-")e(arm?"subs x0,x1,x0\nb.vs Lz5_trap_ovf":"subq %rcx,%rax\njo Lz5_trap_ovf");
  else if(o=="*")e(arm?"mul x2,x1,x0\nsmulh x3,x1,x0\ncmp x3,x2,asr #63\nb.ne Lz5_trap_ovf\nmov x0,x2":"imulq %rcx,%rax\njo Lz5_trap_ovf");
  else{string normal=label(),done=label();bool div=o=="/";
   if(arm){e("cbz x0,Lz5_trap_div\ncmn x0,#1\nb.ne "+normal);e(div?"negs x0,x1\nb.vs Lz5_trap_ovf":"mov x0,#0");e("b "+done+"\n"+normal+":\nsdiv x2,x1,x0");e(div?"mov x0,x2":"msub x0,x2,x0,x1");}
   else{e("testq %rcx,%rcx\njz Lz5_trap_div\ncmpq $-1,%rcx\njne "+normal);e(div?"negq %rax\njo Lz5_trap_ovf":"xorl %eax,%eax");e("jmp "+done+"\n"+normal+":\ncqto\nidivq %rcx");if(!div)e("movq %rdx,%rax");}
   e(done+":");}
  return t;}
 if(n.k=="call"){const string& f=n.a[0].v;
  if(!natUserFn(f)){
   if(f=="int"||f=="float"||f=="bool"||f=="double"){nconv(nexpr(n.a[1]),t);return t;}
   if(f=="floats"||f=="ints"){nconv(nexpr(n.a[1]),"int");push();nimm(f=="floats"?1:2);push();call("z5_arr_new",2);return t;}
   if(f=="copy"){nload(n.a[1].v);push();call("z5_arr_copy",1);return t;}
   if(f=="len"){nload(n.a[1].v);e(arm?"cbz x0,Lz5_trap_null\nldr x0,[x0]":"testq %rax,%rax\njz Lz5_trap_null\nmovq (%rax),%rax");return t;}
   if(f=="sqrt"){nconv(nexpr(n.a[1]),"float");e(arm?"fmov d0,x0\nfsqrt d0,d0\nfmov x0,d0":"movq %rax,%xmm0\nsqrtsd %xmm0,%xmm0\nmovq %xmm0,%rax");return t;}
   if(f=="exp"||f=="tanh"||f=="floor"){nconv(nexpr(n.a[1]),"float");ncallf(f);return t;}
   if(f=="ln"){nconv(nexpr(n.a[1]),"float");ncallf("log");return t;}
   if(f=="abs"){auto a=nexpr(n.a[1]);if(t=="float")e(arm?"and x0,x0,#0x7fffffffffffffff":"btrq $63,%rax");else e(arm?"cmp x0,#0\ncneg x0,x0,mi":"movq %rax,%rcx\nnegq %rcx\ncmovgq %rcx,%rax");(void)a;return t;}
   if(f=="rand"||f=="randn"){call(f=="rand"?"z5_rand":"z5_randn",0);return t;}
   if(f=="seed"){nconv(nexpr(n.a[1]),"int");push();call("z5_seed",1);e(arm?"mov x0,#0":"xorl %eax,%eax");return t;}
  }
  auto& fn=*natFns.at(f);size_t cnt=n.a.size()-1;
  for(size_t k=1;k<n.a.size();k++){auto pt=natOf(fn.a[k].a[0].v);if(natArr(pt))nexpr(n.a[k]);else nconv(nexpr(n.a[k]),pt);push();}
  e(arm?"bl Lznat_"+f:"call Lznat_"+f);
  // temporary arrays made just for this call (e.g. f(floats(3))) are owned by nobody: free them now
  bool temps=false;for(size_t k=1;k<n.a.size();k++)if(n.a[k].k=="call"&&natArr(ntype(n.a[k])))temps=true;
  if(temps){push();for(size_t k=1;k<n.a.size();k++)if(n.a[k].k=="call"&&natArr(ntype(n.a[k]))){int off=16+16*(int)(cnt-k);e(arm?"add x9,sp,#"+to_string(off)+"\nldr x0,[x9]":"movq "+to_string(off)+"(%rsp),%rax");push();call("z5_arr_free",1);}e(arm?"ldr x0,[sp],#16":"movq (%rsp),%rax\naddq $16,%rsp");}
  if(cnt)e(arm?"add sp,sp,#"+to_string(16*cnt):"addq $"+to_string(16*cnt)+",%rsp");
  if(t=="void")e(arm?"mov x0,#0":"xorl %eax,%eax");return t;}
 throw runtime_error("internal: not a native expression");
}
void nbox(const string& t){if(t=="void"){call("z5_nil",0);return;}push();call(t=="float"?"z5_fromfloat":t=="bool"?"z5_bool":natArr(t)?"z5_arr_box":"z5_fromint",1);}
void nunbox(const string& t){if(natArr(t)){push();nimm(t=="floats"?1:2);push();call("z5_arr_unbox",2);return;}push();call(t=="float"?"z5_asfloat":t=="bool"?"z5_truth":"z5_asint",1);}
// assignment to a native variable
void nassign(const string& v,const N& rhs){auto vt=natVars.at(v),t=ntype(rhs);
 if(natArr(vt)){if(t==vt)nexpr(rhs);else if(natAny(t))throw runtime_error("type error: '"+v+"' is "+vt+", a "+t+" cannot be stored in it");else{ex(rhs);nunbox(vt);}
  if(natOwned.count(v)){push();nload(v);push();call("z5_arr_free",1);e(arm?"ldr x0,[sp],#16":"movq (%rsp),%rax\naddq $16,%rsp");}
  nstore(v);return;}
 if(natVal(t)){if(vt!="float"&&t=="float")throw runtime_error("type error: '"+v+"' is "+vt+", a float cannot be stored in it (use int(...))");nconv(nexpr(rhs),vt);}
 else if(natArr(t))throw runtime_error("type error: '"+v+"' is "+vt+", an array cannot be stored in it");
 else{ex(rhs);nunbox(vt);}
 nstore(v);}
// a[i] = value for a native array variable
void nsetindex(const N& target,const N& rhs){const string& av=target.a[0].v;auto at=natVars.at(av),et=at=="floats"?string("float"):string("int"),t=ntype(rhs);
 if(natVal(t)){if(et=="int"&&t=="float")throw runtime_error("type error: '"+av+"' is ints, a float cannot be stored in it (use int(...))");nconv(nexpr(rhs),et);}else{ex(rhs);nunbox(et);}
 push();auto it=ntype(target.a[1]);if(isIntLike(it))nconv(nexpr(target.a[1]),"int");else{ex(target.a[1]);nunbox("int");}
 naddrv(av);e(arm?"ldr x0,[sp],#16\nstr x0,[x2]":"movq (%rsp),%rax\naddq $16,%rsp\nmovq %rax,(%rdx)");}
// fully native function body
void genNative(const N& f,const string& name){
 code.clear();vector<N> ps(f.a.begin()+1,f.a.end()-1);natRetType=natRet.at(name);natBegin(f.a.back(),ps,true);natCheckReturns(f.a.back(),name);natRetLabel=label();
 prologue("Lznat_"+name);
 for(size_t i=0;i<ps.size();i++){int off=16+16*(int)(ps.size()-1-i);e(arm?"add x9,x29,#"+to_string(off)+"\nldr x0,[x9]":"movq "+to_string(off)+"(%rbp),%rax");nstore(ps[i].v);}
 auto oldLoops=loops;loops.clear();st(f.a.back());loops=oldLoops;
 e(arm?"mov x0,#0":"xorl %eax,%eax");e(natRetLabel+":");natFreeOwned();epilogue();all+=code;natStrict=false;natEnabled=false;natVars.clear();natSlot.clear();natFrame=0;natOwned.clear();
}
// return inside a fully native function: an owned array that is returned is moved out (its slot is cleared)
void natReturn(const N& n){
 if(n.a.empty()){e(arm?"mov x0,#0":"xorl %eax,%eax");jump(natRetLabel);return;}
 auto& r=n.a[0];if(natArr(natRetType)){nexpr(r);if(r.k=="var"&&natOwned.count(r.v)){int o=natSlot.at(r.v);e(arm?"sub x9,x29,#"+to_string(o)+"\nstr xzr,[x9]":"movq $0,-"+to_string(o)+"(%rbp)");}}
 else nconv(nexpr(r),natRetType);
 jump(natRetLabel);}
string natTraps(){
 if(arm)return "Lz5_trap_ovf:\nmov x9,sp\nand sp,x9,#-16\nbl "+sym("z5_trap_overflow")+"\nLz5_trap_div:\nmov x9,sp\nand sp,x9,#-16\nbl "+sym("z5_trap_div")+"\nLz5_trap_null:\nmov x9,sp\nand sp,x9,#-16\nbl "+sym("z5_arr_null")+"\n";
 return "Lz5_trap_ovf:\nandq $-16,%rsp\ncall "+sym("z5_trap_overflow")+"\nLz5_trap_div:\nandq $-16,%rsp\ncall "+sym("z5_trap_div")+"\nLz5_trap_null:\nandq $-16,%rsp\ncall "+sym("z5_arr_null")+"\n";
}
