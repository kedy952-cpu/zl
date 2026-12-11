// Included inside H5. Compile-time safety checks (Rust-inspired), run before any code is generated:
//  - a variable must be assigned before it is read (no reading unknown names)
//  - `const` names cannot be assigned again or declared twice
//  - asm and native.* calls are only allowed inside `unsafe { ... }`
set<string> safeGlobals;set<string> natShared;
[[noreturn]] void safeFail(const string& where,const string& msg){throw runtime_error("safety error in "+where+": "+msg);}
void safeExpr(const N& n,set<string>& d,int unsafeDepth,const string& where){
 if(n.k=="num"||n.k=="str")return;
 if(n.k=="var"){if(n.v[0]=='@'||d.count(n.v)||safeGlobals.count(n.v))return;safeFail(where,"'"+n.v+"' is used before it gets a value (assign it first, e.g. "+n.v+" = 0)");}
 if(n.k=="call"){auto& c=n.a[0];
  if(c.k=="field"&&c.a[0].k=="var"&&c.a[0].v=="native"&&!unsafeDepth)safeFail(where,"native."+c.v+"(...) calls outside code, so it must be inside unsafe { ... }");
  if(c.k!="var")safeExpr(c,d,unsafeDepth,where);
  for(size_t i=1;i<n.a.size();i++)safeExpr(n.a[i],d,unsafeDepth,where);return;}
 for(auto& x:n.a)safeExpr(x,d,unsafeDepth,where);
}
void safeStmt(const N& n,set<string>& d,set<string>& consts,int unsafeDepth,const string& where){
 const string& k=n.k;
 if(k=="block"){int u=unsafeDepth+(n.v=="unsafe");for(auto& x:n.a)safeStmt(x,d,consts,u,where);return;}
 if(k=="set"||k=="const"||k=="bind"){
  safeExpr(n.a[1],d,unsafeDepth,where);auto& t=n.a[0];
  if(t.k!="var"){safeExpr(t,d,unsafeDepth,where);return;}
  if(consts.count(t.v))safeFail(where,"'"+t.v+"' is const and cannot be changed");
  if(k=="const"){if(d.count(t.v))safeFail(where,"'"+t.v+"' already exists, a const needs a new name");consts.insert(t.v);}
  d.insert(t.v);return;}
 if(k=="expr"){safeExpr(n.a[0],d,unsafeDepth,where);return;}
 if(k=="asm"){if(!unsafeDepth)safeFail(where,"asm is only allowed inside unsafe { ... }");return;}
 if(k=="if"){size_t i=0;for(;i+1<n.a.size();i+=2){safeExpr(n.a[i],d,unsafeDepth,where);safeStmt(n.a[i+1],d,consts,unsafeDepth,where);}if(i<n.a.size())safeStmt(n.a[i],d,consts,unsafeDepth,where);return;}
 if(k=="while"){safeExpr(n.a[0],d,unsafeDepth,where);safeStmt(n.a[1],d,consts,unsafeDepth,where);return;}
 if(k=="for"||k=="parallel"){safeStmt(n.a[0],d,consts,unsafeDepth,where);safeExpr(n.a[1],d,unsafeDepth,where);safeStmt(n.a[3],d,consts,unsafeDepth,where);safeStmt(n.a[2],d,consts,unsafeDepth,where);return;}
 if(k=="return"){if(!n.a.empty())safeExpr(n.a[0],d,unsafeDepth,where);return;}
 if(k=="compute"){safeExpr(n.a[0],d,unsafeDepth,where);safeStmt(n.a[1],d,consts,unsafeDepth,where);return;}
 if(k=="scenario"){safeExpr(n.a[0],d,unsafeDepth,where);for(size_t i=1;i<n.a.size();i++){auto& c=n.a[i];if(c.v!="default")safeExpr(c.a[0],d,unsafeDepth,where);safeStmt(c.a.back(),d,consts,unsafeDepth,where);}return;}
}

// ---- trust list: untrusted library names only inside unsafe { }, and each such block asks once at run time ----
string trustUse(const N& n){if(n.k=="call"){auto& c=n.a[0];if(c.k=="var")return c.v+"()";if(c.k=="field"&&c.a[0].k=="var")return c.a[0].v+"."+c.v+"()";}if(n.k=="var")return n.v;return "";}
void trustScan(const N& n,map<string,vector<string>>& uses,bool& native){
 if(n.k=="call"){auto& c=n.a[0];string lib;if(c.k=="var"&&zl_name_lib.count(c.v))lib=zl_name_lib[c.v];else if(c.k=="field"&&c.a[0].k=="var"&&zl_name_lib.count(c.a[0].v))lib=zl_name_lib[c.a[0].v];
  if(c.k=="field"&&c.a[0].k=="var"&&c.a[0].v=="native"){native=true;auto& v=uses["@native"];string u="native."+c.v+"()";if(find(v.begin(),v.end(),u)==v.end())v.push_back(u);}
  if(!lib.empty()){auto& v=uses[lib];string u=trustUse(n);if(find(v.begin(),v.end(),u)==v.end())v.push_back(u);for(size_t i=1;i<n.a.size();i++)trustScan(n.a[i],uses,native);if(c.k=="field")return;return;}}
 if(n.k=="var"&&zl_name_lib.count(n.v)){auto& v=uses[zl_name_lib[n.v]];if(find(v.begin(),v.end(),n.v)==v.end())v.push_back(n.v);}
 for(auto& x:n.a)trustScan(x,uses,native);}
void trustOutside(const N& n,const string& where){
 if(n.k=="block"&&n.v=="unsafe")return;
 if(n.k=="var"&&zl_name_lib.count(n.v)){string lib=zl_name_lib[n.v];string shown=lib.rfind("py:",0)==0?lib.substr(3):lib;
  safeFail(where,"'"+n.v+"' comes from the "+shown+" library, which is not on your trust list.\n  Use it inside unsafe { ... }, or trust it with:  zl trust "+lib);}
 for(auto& x:n.a)trustOutside(x,where);}
N trustCall(const string& lib,const vector<string>& blocks){string list;for(size_t i=0;i<blocks.size();i++)list+=to_string(i+1)+"."+blocks[i]+"\n";
 return N{"expr","",{N{"call","",{N{"var","__trust_check",{}},N{"str",lib,{}},N{"str",list,{}}}}}};}
void trustMark(N& n){for(auto& x:n.a)trustMark(x);
 if(n.k=="block"&&n.v=="unsafe"){map<string,vector<string>> uses;bool native=false;for(auto& x:n.a)trustScan(x,uses,native);vector<N> pre;
  for(auto& u:uses){for(auto& b:u.second){auto& all=trustAll[u.first];if(find(all.begin(),all.end(),b)==all.end())all.push_back(b);}if(u.first=="@native"){for(auto& c:zl_untrusted_c)pre.push_back(trustCall(c,u.second));continue;}pre.push_back(trustCall(u.first,u.second));}
  n.a.insert(n.a.begin(),pre.begin(),pre.end());}}
map<string,vector<string>> trustAll;
void trustPass(vector<pair<N,string>>& fs,N& main){
 if(zl_name_lib.empty()&&zl_untrusted_c.empty())return;
 for(auto& f:fs){string owner=f.second.substr(0,f.second.find('.'));if(zl_def_lib.count(owner))continue;trustOutside(f.first.a.back(),f.second+"()");trustMark(f.first.a.back());}
 string lib;set<string> hasCode;for(auto& st:main.a){if(st.k=="expr"&&st.a[0].k=="call"&&st.a[0].a[0].k=="var"){auto& nm=st.a[0].a[0].v;if(nm=="__lib_begin"){lib=st.a[0].a.size()>1?st.a[0].a[1].v:"?";continue;}if(nm=="__lib_end"){lib="";continue;}}
  if(!lib.empty()){hasCode.insert(lib);continue;}trustOutside(st,"the main program");trustMark(st);}
 // a library that runs code when it is imported asks before that code runs
 for(auto& st:main.a)if(st.k=="expr"&&st.a[0].k=="call"&&st.a[0].a[0].k=="var"&&st.a[0].a[0].v=="__lib_begin"&&st.a[0].a.size()>1&&hasCode.count(st.a[0].a[1].v)){
  string l=st.a[0].a[1].v;auto b=trustAll[l];b.push_back("(code that runs when the library is imported)");st=trustCall(l,b);}}
void safeCheck(const vector<pair<N,string>>& fs,const N& main){
 safeGlobals={"__trust_check","__lib_begin","__lib_end","true","false","None","cpu","cuda","metal","rocm","auto","gpu","native","system","sandbox","f","argv","argc","py"};for(auto& g:zl_extra_globals)safeGlobals.insert(g);
 for(auto& m:modules)safeGlobals.insert(m);
 for(auto& f:fs)if(f.second.find('.')==string::npos)safeGlobals.insert(f.second);
 // the main program's variables can be read inside functions (like Python globals)
 set<string> d,c;safeStmt(main,d,c,0,"the main program");
 for(auto& g:d)safeGlobals.insert(g);
 natShared.clear();std::function<void(const N&)> uses=[&](const N& n){if(n.k=="var"&&d.count(n.v))natShared.insert(n.v);for(auto& x:n.a)uses(x);};for(auto& f:fs)uses(f.first.a.back());
 for(auto& f:fs){set<string> fd,fc;for(size_t i=1;i+1<f.first.a.size();i++)fd.insert(f.first.a[i].v);safeStmt(f.first.a.back(),fd,fc,0,f.second+"()");}
}
