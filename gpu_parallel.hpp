// Included inside H5. Restricted, statically typed parallel kernel lowering.
struct GP {
 H5& h; map<string,string> locals; vector<N> caps,bufs; vector<string> ctypes; string definitions;set<string> emitted,active;bool helper=false;string resultType;
 GP(H5& h):h(h){}
 string key(const N& n){if(n.k=="var")return n.v;if(n.k=="field")return key(n.a[0])+"."+n.v;throw runtime_error("GPU capture must be a variable or field");}
 string capture(const N& n,string ty){if(helper)throw runtime_error("GPU helper must receive all inputs as typed parameters");string k=key(n);for(size_t i=0;i<caps.size();i++)if(key(caps[i])==k&&ctypes[i]==ty)return "c"+to_string(i);caps.push_back(n);ctypes.push_back(ty);return "c"+to_string(caps.size()-1);}
 string buffer(const N& n){if(helper)throw runtime_error("GPU helper cannot access external buffers");string k=key(n);for(size_t i=0;i<bufs.size();i++)if(key(bufs[i])==k)return "b"+to_string(i);bufs.push_back(n);return "b"+to_string(bufs.size()-1);}
 using E=pair<string,string>;
 string type(string t){if(t=="int"||t=="bool")return "int";if(t=="float"||t=="double")return "float";if(t=="void")return t;if(h.gpuStructs.count(t)){emitStruct(t);return "Z_"+t;}throw runtime_error("Unsupported GPU type: "+t);}
 void emitStruct(string t){string k="s:"+t;if(emitted.count(k))return;if(!active.insert(k).second)throw runtime_error("Recursive GPU struct: "+t);string d="struct Z_"+t+" {\n";for(auto& f:h.gpuStructs.at(t))d+=type(f.second)+" f_"+f.first+";\n";d+="};\n";definitions+=d;active.erase(k);emitted.insert(k);}
 E localField(const N& n){if(n.k=="var"&&locals.count(n.v))return {"v_"+n.v,locals.at(n.v)};if(n.k=="field"){auto a=localField(n.a[0]);if(a.first.empty())return {"",""};if(a.second.rfind("Z_",0)!=0)throw runtime_error("GPU field requires struct");for(auto& f:h.gpuStructs.at(a.second.substr(2)))if(f.first==n.v)return {a.first+".f_"+n.v,type(f.second)};throw runtime_error("Unknown GPU field: "+n.v);}return {"",""};}
 void emitFunction(string name){string k="f:"+name;if(emitted.count(k))return;if(!active.insert(k).second)throw runtime_error("Recursive GPU helper: "+name);auto f=h.gpuFunctions.at(name);auto old=locals;bool was=helper;auto oldRet=resultType;locals.clear();helper=true;resultType=type(f.a[0].v);string d="inline "+resultType+" fn_"+name+"(";for(size_t i=1;i+1<f.a.size();i++){auto p=f.a[i];if(p.a[0].v.empty()||p.a.size()!=1)throw runtime_error("GPU helper requires typed parameters without defaults: "+name);auto ty=type(p.a[0].v);locals[p.v]=ty;d+=(i==1?"":",")+ty+" v_"+p.v;}d+=")"+stmt(f.a.back());definitions+=d;locals=old;helper=was;resultType=oldRet;active.erase(k);emitted.insert(k);}

 E expr(const N& n,string want=""){
  if(n.k=="num"){bool f=n.v.find_first_of(".eE")!=string::npos && n.v.rfind("0x",0)!=0 && n.v.rfind("0X",0)!=0;return {f?"float("+n.v+")":n.v,f?"float":"int"};}
  if(n.k=="var"||n.k=="field"){auto local=localField(n);if(!local.first.empty())return local;string ty=want.empty()?"float":want;if(ty!="int"&&ty!="float")throw runtime_error("GPU captures must be scalar fields");return {capture(n,ty),ty};}
  if(n.k=="un"){auto a=expr(n.a[0],want);return {"("+n.v+a.first+")",n.v=="!"?"int":a.second};}
  if(n.k=="bin"){string w=n.v=="%"?"int":want;auto a=expr(n.a[0],w),b=expr(n.a[1],w);bool cmp=n.v=="<"||n.v==">"||n.v=="<="||n.v==">="||n.v=="=="||n.v=="!="||n.v=="&&"||n.v=="||";return {"("+a.first+n.v+b.first+")",cmp?"int":(a.second=="float"||b.second=="float"?"float":"int")};}
  if(n.k=="call"&&n.a[0].k=="var"){string f=n.a[0].v;if((f=="int"||f=="float"||f=="double")&&n.a.size()==2){string ty=f=="int"?"int":"float";auto a=expr(n.a[1],ty);return {ty+"("+a.first+")",ty};}
   if((f=="buffer_read_u8"||f=="buffer_read_f32"||f=="buffer_read_i32")&&n.a.size()==3){string b=buffer(n.a[1]),ix=expr(n.a[2],"int").first;return {"zl_"+f+"("+b+",sizes["+b.substr(1)+"],int("+ix+"),err)",f=="buffer_read_f32"?"float":"int"};}
   if(h.gpuStructs.count(f)&&n.a.size()==1){string ty=type(f),r=ty+"{";auto &ds=h.gpuDefaults.at(f);for(size_t i=0;i<ds.size();i++){auto v=expr(ds[i],type(h.gpuStructs.at(f)[i].second));string ft=type(h.gpuStructs.at(f)[i].second);r+=(i?",":"")+(ft=="float"||ft=="int"?ft+"("+v.first+")":v.first);}return {r+"}",ty};}
   if(h.gpuFunctions.count(f)){auto &fn=h.gpuFunctions.at(f);if(n.a.size()!=fn.a.size()-1)throw runtime_error("GPU helper argument count: "+f);string r="fn_"+f+"(";for(size_t i=1;i<n.a.size();i++){auto a=expr(n.a[i],type(fn.a[i].a[0].v));r+=(i==1?"":",")+a.first;}emitFunction(f);return {r+")",type(fn.a[0].v)};}
  }
  throw runtime_error("Unsupported GPU expression: "+n.k+" "+n.v);
 }
 string stmt(const N& n){
  if(n.k=="block"){string r="{\n";auto old=locals;for(auto& x:n.a)r+=stmt(x);locals=old;return r+"}\n";}
  if(n.k=="set"){auto local=localField(n.a[0]);string ty=n.v.empty()?local.second:type(n.v);auto a=expr(n.a[1],ty);if(!local.first.empty())return local.first+"="+a.first+";\n";if(n.a[0].k!="var")throw runtime_error("GPU cannot assign captured fields");if(ty.empty())ty=a.second;locals[n.a[0].v]=ty;return ty+" v_"+n.a[0].v+"="+a.first+";\n";}
  if(n.k=="return"&&helper){if(n.a.empty())return "return;\n";return "return "+expr(n.a[0],resultType).first+";\n";}
  if(n.k=="while")return "while("+expr(n.a[0]).first+")"+stmt(n.a[1]);
  if(n.k=="for"){auto old=locals;string a=stmt(n.a[0]);string b=expr(n.a[1]).first;string c=stmt(n.a[2]);if(c.size()<2)throw runtime_error("Invalid GPU for step");c.resize(c.size()-2);string body=stmt(n.a[3]);locals=old;return "{\n"+a+"for(;"+b+";"+c+")"+body+"}\n";}
  if(n.k=="if"){string r;size_t i=0;for(;i+1<n.a.size();i+=2)r+=(i?"else if(":"if(")+expr(n.a[i]).first+")"+stmt(n.a[i+1]);if(i<n.a.size())r+="else "+stmt(n.a[i]);return r;}
  if(n.k=="expr"){auto& c=n.a[0];if(c.k=="call"&&c.a.size()==4&&c.a[0].k=="var"){string f=c.a[0].v;if(f=="buffer_write_u8"||f=="buffer_write_f32"||f=="buffer_write_i32"){string b=buffer(c.a[1]);string ix=expr(c.a[2],"int").first;string val=expr(c.a[3],f=="buffer_write_f32"?"float":"int").first;string ty=f=="buffer_write_f32"?"float":f=="buffer_write_i32"?"int":"uchar";int size=ty=="uchar"?1:4;return "{int off=int("+ix+");"+(ty=="uchar"?"int value=int("+val+");":"")+"if(off>=0 && uint(off)<=sizes["+b.substr(1)+"] && sizes["+b.substr(1)+"]-uint(off)>="+to_string(size)+" && off%"+to_string(size)+"==0"+(ty=="uchar"?" && value>=0 && value<=255":"")+"){*((device "+ty+"*)("+b+"+off))="+ty+"("+(ty=="uchar"?"value":val)+");}else atomic_store_explicit(err,1,memory_order_relaxed);}\n";}}}
  throw runtime_error("Unsupported GPU statement: "+n.k);
 }
};
void parallelGPU(const N& n){
 if(!deviceDepth)throw runtime_error("parallel requires compute(device)");
 auto &a=n.a[0],&b=n.a[1],&c=n.a[2];
 if(a.k!="set"||a.a[0].k!="var"||a.a[1].k!="num"||a.a[1].v!="0"||b.k!="bin"||b.v!="<"||b.a[0].k!="var"||b.a[0].v!=a.a[0].v||c.k!="set"||c.a[0].v!=a.a[0].v||c.a[1].k!="bin"||c.a[1].v!="+"||c.a[1].a[0].v!=a.a[0].v||c.a[1].a[1].k!="num"||c.a[1].a[1].v!="1")throw runtime_error("parallel requires i=0; i<count; i++");
 GP g(*this);g.locals[a.a[0].v]="int";string body=g.stmt(n.a[3]);if(g.bufs.empty()||g.bufs.size()>28)throw runtime_error("parallel requires 1..28 output buffers");
 string source="#include <metal_stdlib>\nusing namespace metal;\n" R"MSL(
inline int zl_buffer_read_u8(device uchar* b,uint size,int i,device atomic_int* err){if(i<0||uint(i)>=size){atomic_store_explicit(err,1,memory_order_relaxed);return 0;}return int(b[i]);}
inline float zl_buffer_read_f32(device uchar* b,uint size,int i,device atomic_int* err){if(i<0||uint(i)>size||size-uint(i)<4||i%4){atomic_store_explicit(err,1,memory_order_relaxed);return 0.0f;}return *((device float*)(b+i));}
inline int zl_buffer_read_i32(device uchar* b,uint size,int i,device atomic_int* err){if(i<0||uint(i)>size||size-uint(i)<4||i%4){atomic_store_explicit(err,1,memory_order_relaxed);return 0;}return *((device int*)(b+i));}
)MSL"+g.definitions+"kernel void zl_parallel(";for(size_t i=0;i<g.bufs.size();i++)source+="device uchar* b"+to_string(i)+" [[buffer("+to_string(i)+")]],";size_t k=g.bufs.size();source+="device const uint* sizes [[buffer("+to_string(k)+")]],device const uint* cap [[buffer("+to_string(k+1)+")]],device atomic_int* err [[buffer("+to_string(k+2)+")]],uint tid [[thread_position_in_grid]]){\nint v_"+a.a[0].v+"=int(tid);\n";for(size_t i=0;i<g.caps.size();i++)source+=g.ctypes[i]+" c"+to_string(i)+"=as_type<"+g.ctypes[i]+">(cap["+to_string(i)+"]);\n";source+=body+"}\n";
 string cpu=label(),done=label();dev();zerojump(cpu);dev();push();dev();push();imm(0);saveDev();N args={"array","",{{"str",source,{}},b.a[1],{"array","",g.bufs},{"array","",g.caps}}};string types;for(auto& t:g.ctypes)types+=t=="int"?'i':'f';args.a.push_back({"str",types,{}});ex(args);push();call("z5_parallel",2);pop(0);if(!arm)e("movq %rdi,%rax");saveDev();jump(done);e(cpu+":");N loop=n;loop.k="for";deviceDepth--;st(loop);deviceDepth++;e(done+":");
}
