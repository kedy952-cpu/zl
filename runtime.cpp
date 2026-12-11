#include <sys/ioctl.h>
#include <fstream>
#include <thread>
#include <future>
#include <deque>
#include <csignal>
#include <sys/mman.h>
#include <sys/stat.h>
#include <chrono>
#include <dlfcn.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdexcept>
using namespace std;
static bool started=false;
static string quote(const string&s){string r="'";for(char c:s)r+=c=='\''?"'\\''":string(1,c);return r+"'";}
static const char* result(string s){return strdup(s.c_str());}
static const char* execute(string command,bool capture){if(!capture){int r=system(command.c_str());return result(to_string(r<0?-1:WIFEXITED(r)?WEXITSTATUS(r):128+WTERMSIG(r)));} FILE*f=popen(command.c_str(),"r");if(!f)return result("");string s;char b[4096];size_t n;while((n=fread(b,1,sizeof b,f)))s.append(b,n);pclose(f);return result(s);}
extern "C" long zl_isnum(const char*s){if(!*s)return 0;for(;*s;s++)if(*s<'0'||*s>'9')return 0;return 1;}
extern "C" long zl_isletter(const char*s){if(!*s)return 0;for(;*s;s++)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')))return 0;return 1;}
extern "C" const char* zl_exec(const char*c,long cap,const char*enc){if(strcmp(enc,"UTF-8")&&strcmp(enc,"utf-8")){cerr<<"Only UTF-8 supported\n";exit(1);}return execute(c,cap);}
extern "C" long zl_start(){
#ifdef __linux__
 if(system("command -v bwrap >/dev/null 2>&1")!=0){cerr<<"Sandbox requires bubblewrap\n";exit(1);}
#else
 cerr<<"Sandbox is unavailable on this platform; refusing unsandboxed execution\n";exit(1);
#endif
 started=true;return 1;}
extern "C" const char* zl_sandbox(const char*c,const char*s){if(!started){cerr<<"Call startsandbox() first\n";exit(1);} 
#ifdef __linux__
 string prefix="env -i PATH=/usr/bin:/bin bwrap --unshare-all --die-with-parent --new-session --ro-bind /usr /usr --ro-bind-try /bin /bin --ro-bind-try /lib /lib --ro-bind-try /lib64 /lib64 --proc /proc --dev /dev --tmpfs /tmp --chdir /tmp -- /bin/sh -c ";return execute("printf %s "+quote(s)+" | "+prefix+quote(c),true);
#else
 return result("");
#endif
}

#include <iostream>
#include <string>
#include <list>
extern "C" const char* zl_input(const char* prompt){static std::list<std::string> lines;std::cout<<prompt<<std::flush;std::string line;std::getline(std::cin,line);lines.push_back(line);return lines.back().c_str();}
extern "C" void zl_print_string(const char* s){std::cout<<s;}
extern "C" void zl_print_int(long long n){std::cout<<n;}
extern "C" void zl_print_newline(){std::cout<<std::endl;}

#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
static bool zm_gpu=false;
using zm_fn=int(*)(int,long long,long long,long long*);
static zm_fn zm_load(){static zm_fn fn=[]()->zm_fn{const char* path=std::getenv("ZL_CUDA_LIBRARY");if(!path)return nullptr;void* h=dlopen(path,RTLD_NOW|RTLD_LOCAL);return h?reinterpret_cast<zm_fn>(dlsym(h,"zl_cuda_compute")):nullptr;}();return fn;}
extern "C" long long zl_cuda_available(){auto f=zm_load();return f&&f(-1,0,0,nullptr)==0;}
extern "C" long long zl_zmath_component(long long d){if(d!=0&&d!=1){std::fprintf(stderr,"Invalid component\n");std::exit(1);}if(d&&!zl_cuda_available()){std::fprintf(stderr,"CUDA unavailable; NVIDIA GPU and ZL_CUDA_LIBRARY required\n");std::exit(1);}zm_gpu=d;return d;}
static long long zm_calc(int op,long long a,long long b){if(!zm_gpu)return (long long)(op?(unsigned long long)a-(unsigned long long)b:(unsigned long long)a+(unsigned long long)b);long long r=0;auto f=zm_load();if(!f||f(op,a,b,&r)){std::fprintf(stderr,"CUDA computation failed\n");std::exit(1);}return r;}
extern "C" long long zl_zmath_add(long long a,long long b){return zm_calc(0,a,b);}
extern "C" long long zl_zmath_sub(long long a,long long b){return zm_calc(1,a,b);}
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <limits>
using zl_compute_fn=int(*)(int,long long,long long,long long*);
static zl_compute_fn zl_backend(int d){
 static zl_compute_fn f[4]={}; static bool tried[4]={};
 if(d<1||d>3)return nullptr;if(tried[d])return f[d];tried[d]=true;
 const char* keys[]={"","ZL_CUDA_COMPUTE","ZL_METAL_COMPUTE","ZL_ROCM_COMPUTE"};
 const char* names[]={"","cuda","metal","rocm"};
 const char* env=std::getenv(keys[d]);const char* home=std::getenv("HOME");
 std::string path=env?env:std::string(home?home:"")+"/.zl/compute/"+names[d]+".so";
 void* h=dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL);if(h)f[d]=reinterpret_cast<zl_compute_fn>(dlsym(h,"zl_device_op"));return f[d];
}
extern "C" long long zl_compute_available(long long d){if(d==0)return 1;if(d==4)return zl_compute_available(1)||zl_compute_available(2)||zl_compute_available(3);if(d<1||d>3)return 0;auto f=zl_backend((int)d);return f&&f(-1,0,0,nullptr)==0;}
extern "C" long long zl_compute_select(long long d){if(d==4){for(int i=1;i<=3;i++)if(zl_compute_available(i))return i;return 0;}if(!zl_compute_available(d)){std::fprintf(stderr,"ZL compute device unavailable: %lld\n",d);std::exit(1);}return d;}
extern "C" long long zl_compute_op(long long d,long long op,long long a,long long b){
 if(op=='/'&&(!b||(a==std::numeric_limits<long long>::min()&&b==-1))){std::fprintf(stderr,"Invalid integer division\n");std::exit(1);}
 if(!d){auto x=(unsigned long long)a,y=(unsigned long long)b;switch(op){case '+':return (long long)(x+y);case '-':return (long long)(x-y);case '*':return (long long)(x*y);case '/':return a/b;}}
 else{auto f=zl_backend((int)d);long long r=0;if(f&&f((int)op,a,b,&r)==0)return r;}
 std::fprintf(stderr,"ZL compute operation failed\n");std::exit(1);
}
#include <map>
#include <memory>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <climits>
namespace z5 {
// values are counted like C++ shared_ptr: every container, variable and field that holds a value adds 1;
// a value nobody holds is deleted at the start of the next statement (the end of a C++ full-expression)
struct V;static std::vector<V*> temps;static std::vector<size_t> frames;void ref_inc(V*);void ref_dec(V*);
struct Ref{V* p=nullptr;Ref(){} Ref(V* x):p(x){ref_inc(p);} Ref(const Ref& o):p(o.p){ref_inc(p);} Ref(Ref&& o)noexcept:p(o.p){o.p=nullptr;}
 Ref& operator=(const Ref& o){if(o.p!=p){ref_inc(o.p);ref_dec(p);p=o.p;}return *this;} Ref& operator=(Ref&& o)noexcept{if(this!=&o){ref_dec(p);p=o.p;o.p=nullptr;}return *this;}
 Ref& operator=(V* x){if(x!=p){ref_inc(x);ref_dec(p);p=x;}return *this;} ~Ref(){ref_dec(p);} operator V*()const{return p;} V* operator->()const{return p;} V* get()const{return p;}};
using VL=std::vector<Ref>;
struct V{enum K{Nil,Int,Real,Text,List,Obj,Namespace,Arr}k=Nil;long long i=0;double d=0;std::string s;VL a;std::map<std::string,Ref> fields;int rc=0;bool queued=false;};
inline void ref_inc(V* v){if(v)v->rc++;}
inline void ref_dec(V* v){if(v&&--v->rc<=0){v->rc=0;if(!v->queued){v->queued=true;temps.push_back(v);}}}
using E=std::map<std::string,Ref>;using F=V*(*)(V*,V*);static std::map<std::string,F> funcs;static std::map<std::string,Ref> globals;static std::map<std::string,bool> modules;
[[noreturn]] void fail(std::string s){std::cerr<<"ZL: "<<s<<std::endl;std::exit(1);} V* make(V::K k){auto v=new V;v->k=k;v->queued=true;temps.push_back(v);return v;} V* integer(long long i){auto v=make(V::Int);v->i=i;return v;} V* real(double d){auto v=make(V::Real);v->d=d;return v;} V* text(std::string s){auto v=make(V::Text);v->s=s;return v;} long long asint(V*v){if(!v||v->k!=V::Int)fail("Integer required");return v->i;} double num(V*v){if(v->k==V::Int)return (double)v->i;if(v->k==V::Real)return v->d;fail("Number required");} bool truth(V*v){if(!v||v->k==V::Nil)return false;if(v->k==V::Int)return v->i!=0;if(v->k==V::Real)return v->d!=0;if(v->k==V::Text)return !v->s.empty();if(v->k==V::List)return !v->a.empty();return true;} static std::string (*py_repr)(V*)=nullptr;
std::string show(V*v){if(!v||v->k==V::Nil)return "None";if(v->k==V::Text)return v->s;if(v->k==V::Int)return std::to_string(v->i);if(v->k==V::Real){std::ostringstream s;s<<std::setprecision(15)<<v->d;return s.str();}if(v->k==V::Arr){auto p=(long long*)v->i;std::string r=p[1]==1?"floats[":"ints[";long long n=p[0];for(long long i=0;i<n&&i<20;i++){if(i)r+=", ";if(p[1]==1){double d;std::memcpy(&d,&p[2+i],8);std::ostringstream o;o<<std::setprecision(6)<<d;r+=o.str();}else r+=std::to_string(p[2+i]);}if(n>20)r+=", ... ("+std::to_string(n)+" items)";return r+"]";}if(v->k==V::List){std::string r="[";for(size_t i=0;i<v->a.size();i++){if(i)r+=", ";auto e=v->a[i];r+=e&&e->k==V::Text?"\""+e->s+"\"":show(e);}return r+"]";}if(v->k==V::Obj&&py_repr&&v->fields.count("__pyid"))return py_repr(v);
 if(v->k==V::Obj&&v->s=="dict"){std::string r="{";bool first=true;for(auto& f:v->fields){if(!first)r+=", ";first=false;r+=f.first+": "+(f.second&&f.second->k==V::Text?"\""+f.second->s+"\"":show(f.second));}return r+"}";}
 if(v->k==V::Obj)return "<"+v->s+">";return v->s;} V* invoke(std::string n,V*self,V*args){auto i=funcs.find(n);if(i==funcs.end())fail("Unknown function: "+n);return i->second(self,args);} V* construct(std::string n,V*args){auto v=make(V::Obj);v->s=n;invoke(n+".__construct__",v,args);return v;} }
using Z5V=z5::V;using Z5E=z5::E;
namespace zpy{z5::V* method(z5::V*,const std::string&,z5::VL&);z5::V* field(z5::V*,const std::string&);void setfield(z5::V*,const std::string&,z5::V*);z5::V* index(z5::V*,z5::V*);void setindex(z5::V*,z5::V*,z5::V*);std::string repr(z5::V*);z5::V* ns_method(const std::string&,z5::VL&);z5::V* tolist(z5::V*);long long length(z5::V*);}
static inline bool is_py(z5::V* v){return v&&v->k==z5::V::Obj&&v->fields.count("__pyid");}

namespace z5{static const char* kind_name(V*v){static const char* n[]={"None","int","float","string","list","object","namespace","array"};return v?n[v->k]:"None";}
static std::string type_name(V*v){if(v&&v->k==V::Obj)return v->s;if(v&&v->k==V::Arr)return ((long long*)v->i)[1]==1?"floats":"ints";return kind_name(v);}
// Rust-style: once a variable has a value, it keeps its type (None can become anything, int<->float allowed)
static void check_type(const std::string& n,V*old,V*v){if(!old||!v||n[0]=='@'||old->k==V::Nil||v->k==V::Nil)return;
 bool num_old=old->k==V::Int||old->k==V::Real,num_new=v->k==V::Int||v->k==V::Real;if(num_old&&num_new)return;
 if(old->k==v->k&&(old->k!=V::Obj||old->s==v->s))return;
 fail("type error: '"+n+"' is "+type_name(old)+", it cannot become "+type_name(v)+" (a variable keeps its type; use a new name)");}}

// ZL_ARRAYS_V1 — typed arrays: one memory block [length][kind][items...], kind 1 = floats (double), 2 = ints (int64)
extern "C" long long* z5_arr_new(long long n,long long kind){if(n<0||n>(1LL<<31))z5::fail("array size must be between 0 and 2147483648, got "+std::to_string(n));auto p=(long long*)std::calloc((size_t)n+2,8);if(!p)z5::fail("out of memory");p[0]=n;p[1]=kind;return p;}
extern "C" void z5_arr_free(long long* p){std::free(p);}
extern "C" long long* z5_arr_copy(long long* p){if(!p)z5::fail("copy: empty array");auto q=z5_arr_new(p[0],p[1]);std::memcpy(q+2,p+2,(size_t)p[0]*8);return q;}
extern "C" void z5_arr_bounds(long long i,long long n){z5::fail("array index "+std::to_string(i)+" is out of range (array has "+std::to_string(n)+" items)");}
extern "C" void z5_arr_null(){z5::fail("array has no value (it was never created, or it was moved)");}
extern "C" Z5V* z5_arr_box(long long* p){if(!p)z5::fail("array has no value");auto v=z5::make(Z5V::Arr);v->i=(long long)p;return v;}
extern "C" long long* z5_arr_unbox(Z5V* v,long long kind){if(!v||v->k!=Z5V::Arr)z5::fail(std::string("type error: expected ")+(kind==1?"floats":"ints")+", got "+z5::type_name(v));auto p=(long long*)v->i;if(p[1]!=kind)z5::fail(std::string("type error: expected ")+(kind==1?"floats":"ints")+", got "+z5::type_name(v));return p;}
static Z5V* z5_arr_get(Z5V* v,long long i){auto p=(long long*)v->i;if(i<0||i>=p[0])z5_arr_bounds(i,p[0]);if(p[1]==1){double d;std::memcpy(&d,&p[2+i],8);return z5::real(d);}return z5::integer(p[2+i]);}
static void z5_arr_set(Z5V* v,long long i,Z5V* x){auto p=(long long*)v->i;if(i<0||i>=p[0])z5_arr_bounds(i,p[0]);if(p[1]==1){double d=z5::num(x);std::memcpy(&p[2+i],&d,8);}else{if(x->k!=Z5V::Int)z5::fail("type error: ints array needs an int, got "+z5::type_name(x));p[2+i]=x->i;}}
// random numbers (xorshift, seedable) and math for native code
static unsigned long long z5_rng=0x9E3779B97F4A7C15ULL;
extern "C" void z5_seed(long long s){z5_rng=(unsigned long long)s*0x9E3779B97F4A7C15ULL+1;}
static double z5_uniform(){z5_rng^=z5_rng<<13;z5_rng^=z5_rng>>7;z5_rng^=z5_rng<<17;return (z5_rng>>11)*(1.0/9007199254740992.0);}
extern "C" long long z5_rand(){double d=z5_uniform();long long b;std::memcpy(&b,&d,8);return b;}
extern "C" long long z5_randn(){double u=z5_uniform(),w=z5_uniform();if(u<1e-300)u=1e-300;double d=std::sqrt(-2*std::log(u))*std::cos(6.283185307179586*w);long long b;std::memcpy(&b,&d,8);return b;}

extern "C" Z5V* z5_nil(){return z5::make(Z5V::Nil);} extern "C" Z5V* z5_number(const char*s){try{std::string x(s);if(x.find_first_of(".eE")!=std::string::npos&&x.rfind("0x",0)!=0&&x.rfind("0X",0)!=0)return z5::real(std::stod(x));return z5::integer(std::stoll(x,nullptr,x.rfind("0x",0)==0||x.rfind("0X",0)==0?16:10));}catch(...){z5::fail("Invalid number");}} extern "C" Z5V* z5_text(const char*s){return z5::text(s);} extern "C" Z5V* z5_list(){return z5::make(Z5V::List);} extern "C" Z5V* z5_append(Z5V*l,Z5V*v){l->a.push_back(v);return l;} namespace z5{static Z5E* main_env=nullptr;}
// C++-style cleanup: each function call is a frame; at the start of every statement the values made since the
// frame began that nothing holds any more are deleted (like temporaries at the end of a C++ full-expression)
extern "C" void z5_frame_enter(){z5::frames.push_back(z5::temps.size());}
extern "C" void z5_frame_leave(){if(!z5::frames.empty())z5::frames.pop_back();}
extern "C" void z5_gc(){auto& t=z5::temps;size_t base=z5::frames.empty()?0:z5::frames.back();if(t.size()<=base)return;
 for(size_t i=base;i<t.size();i++){z5::V* v=t[i];v->queued=false;if(v->rc==0)delete v;}t.resize(base);}
extern "C" Z5E* z5_env(){auto e=new Z5E;if(!z5::main_env)z5::main_env=e;return e;} extern "C" void z5_dropenv(Z5E*e){delete e;} extern "C" Z5V* z5_bin(const char*op,Z5V*a,Z5V*b,long long d);extern "C" Z5V* z5_get(Z5E*e,const char*n);extern "C" Z5V* z5_set(Z5E*e,const char*n,Z5V*v);
// x = x + y : text is extended in place when only x holds it (like std::string +=)
extern "C" Z5V* z5_addto(Z5E*e,const char*n,Z5V*v,long long d){auto i=e->find(n);
 if(i!=e->end()){Z5V* cur=i->second;if(cur&&cur->k==Z5V::Text&&v&&v->k==Z5V::Text&&cur->rc==1){cur->s+=v->s;return cur;}
  if(cur&&cur->k==Z5V::List&&v&&v->k==Z5V::List&&cur->rc==1&&v!=cur){for(auto& x:v->a)cur->a.push_back(x);return cur;}}
 Z5V* cur=z5_get(e,n);Z5V* r=z5_bin("+",cur,v,d);return z5_set(e,n,r);}
extern "C" Z5V* z5_set(Z5E*e,const char*n,Z5V*v){auto i=e->find(n);if(i!=e->end())z5::check_type(n,i->second,v);(*e)[n]=v;return v;}
extern "C" Z5V* z5_bind(Z5E*e,const char*n,Z5V*v){(*e)[n]=v;return v;} extern "C" void z5_register(const char*n,z5::F f){if(!z5::funcs.emplace(n,f).second)z5::fail("Duplicate function");} extern "C" void z5_module(const char*n){z5::modules[n]=true;} extern "C" Z5V* z5_get(Z5E*e,const char*n){std::string s=n;if(e->count(s))return e->at(s);if(z5::main_env&&e!=z5::main_env&&z5::main_env->count(s))return z5::main_env->at(s);if(z5::globals.count(s))return z5::globals.at(s);if(z5::modules.count(s)){auto v=z5::construct(s,z5_list());z5::globals[s]=v;return v;}static std::map<std::string,int> constants={{"cpu",0},{"cuda",1},{"metal",2},{"rocm",3},{"auto",4},{"true",1},{"false",0}};if(constants.count(s))return z5::integer(constants[s]);if(s=="None")return z5_nil();if(s=="gpu"||s=="native"||s=="system"||s=="sandbox"||s=="f"||s=="py"){auto v=z5::make(Z5V::Namespace);v->s=s;return v;}if(z5::funcs.count(s)){auto fv=z5::make(Z5V::Obj);fv->s="__fn";fv->fields["name"]=z5::text(s);return fv;}z5::fail("Unknown variable: "+s);}
extern "C" Z5V* z5_field(Z5V*v,const char*n){if(is_py(v)&&!v->fields.count(n))return zpy::field(v,n);if(v->k!=Z5V::Obj||!v->fields.count(n))z5::fail(std::string("Unknown field: ")+n);return v->fields.at(n);} extern "C" Z5V* z5_setfield(Z5V*v,const char*n,Z5V*x){if(is_py(v)){zpy::setfield(v,n,x);return x;}if(v->k!=Z5V::Obj)z5::fail("Object required");v->fields[n]=x;return x;} extern "C" Z5V* z5_index(Z5V*v,Z5V*i){if(is_py(v))return zpy::index(v,i);if(v->k==Z5V::Obj&&v->s=="dict"){auto k=z5::show(i);if(!v->fields.count(k))z5::fail("dict has no key "+k);return v->fields[k];}auto n=z5::asint(i);if(v->k==Z5V::Arr)return z5_arr_get(v,n);if(v->k==Z5V::Text){long long c=0;size_t b=0;for(size_t j=0;j<v->s.size();j++)if(((unsigned char)v->s[j]&0xC0)!=0x80){if(c==n){b=j;break;}c++;b=v->s.size();}if(n<0||b>=v->s.size())z5::fail("Invalid string index");size_t e=b+1;while(e<v->s.size()&&((unsigned char)v->s[e]&0xC0)==0x80)e++;return z5::text(v->s.substr(b,e-b));}if(v->k!=Z5V::List||n<0||(unsigned long long)n>=v->a.size()){if(v->k!=Z5V::List)z5::fail("Only lists and strings can be indexed");z5::fail("List index "+std::to_string(n)+" is out of range (list has "+std::to_string(v->a.size())+" items)");}return v->a[n];} extern "C" Z5V* z5_setindex(Z5V*v,Z5V*i,Z5V*x){if(is_py(v)){zpy::setindex(v,i,x);return x;}if(v->k==Z5V::Obj&&v->s=="dict"){v->fields[z5::show(i)]=x;return x;}if(v->k==Z5V::Arr){z5_arr_set(v,z5::asint(i),x);return x;}if(v->k==Z5V::Text)z5::fail("Strings cannot be changed by index; use re.replace or substr");z5_index(v,i);return v->a[z5::asint(i)]=x;} extern "C" Z5V* z5_arg(Z5V*v,long long i){return i>=0&&(unsigned long long)i<v->a.size()?v->a[i]:nullptr;} extern "C" Z5V* z5_required(Z5V*v){if(!v)z5::fail("Missing argument");return v;} extern "C" long long z5_truth(Z5V*v){return z5::truth(v);} extern "C" Z5V* z5_bool(long long i){return z5::integer(i!=0);} extern "C" Z5V* z5_cast(Z5V*v,const char*t){
    if(v->k==Z5V::Obj || v->k==Z5V::List)
        return v;
    std::string s=t;if(s=="any")return v;if(s=="floats"||s=="ints"){z5_arr_unbox(v,s=="floats"?1:2);return v;}if(v->k==Z5V::Arr)z5::fail("type error: expected "+s+", got "+z5::type_name(v));if(s=="float"||s=="double")return z5::real(s=="float"?(double)(float)z5::num(v):z5::num(v));if(s=="string"||s=="char"){if(v->k!=Z5V::Text)z5::fail("String required");return v;}if(s=="bool")return z5_bool(z5_truth(v));if(s=="void")return z5_nil();if(v->k!=Z5V::Int)z5::fail("Integer required");return v;}
extern "C" long long z5_select(Z5V*v){return zl_compute_select(z5::asint(v));} extern "C" Z5V* z5_un(const char*o,Z5V*v){if(*o=='!')return z5_bool(!z5_truth(v));if(*o=='+')return v;if(v->k==Z5V::Int){if(v->i==LLONG_MIN)z5::fail("integer overflow: -("+std::to_string(v->i)+")");return z5::integer(-v->i);}return z5::real(-z5::num(v));}
extern "C" Z5V* z5_bin(const char*op,Z5V*a,Z5V*b,long long d){std::string o=op;if(o=="+"&&a&&b&&a->k==Z5V::List&&b->k==Z5V::List){auto l=z5::make(Z5V::List);l->a=a->a;for(auto& x:b->a)l->a.push_back(x);return l;}if(o=="=="||o=="!="){bool eq=false;if(a->k==Z5V::Int&&b->k==Z5V::Int)eq=a->i==b->i;else if((a->k==Z5V::Int||a->k==Z5V::Real)&&(b->k==Z5V::Int||b->k==Z5V::Real))eq=z5::num(a)==z5::num(b);else if(a->k==Z5V::Text&&b->k==Z5V::Text)eq=a->s==b->s;else eq=a==b||(a->k==Z5V::Nil&&b->k==Z5V::Nil);return z5_bool(o=="=="?eq:!eq);}if(o=="+"&&a->k==Z5V::Text&&b->k==Z5V::Text)return z5::text(a->s+b->s);if(o=="<"||o==">"||o=="<="||o==">="){if(a->k==Z5V::Int&&b->k==Z5V::Int)return z5_bool(o=="<"?a->i<b->i:o==">"?a->i>b->i:o=="<="?a->i<=b->i:a->i>=b->i);double x=z5::num(a),y=z5::num(b);return z5_bool(o=="<"?x<y:o==">"?x>y:o=="<="?x<=y:x>=y);}if(a->k==Z5V::Int&&b->k==Z5V::Int){if(o=="%"){if(d)z5::fail("GPU remainder unsupported");if(!b->i||(a->i==LLONG_MIN&&b->i==-1))z5::fail("Invalid remainder");return z5::integer(a->i%b->i);}if(!d&&(o=="+"||o=="-"||o=="*")){long long r;bool bad=o=="+"?__builtin_add_overflow(a->i,b->i,&r):o=="-"?__builtin_sub_overflow(a->i,b->i,&r):__builtin_mul_overflow(a->i,b->i,&r);if(bad)z5::fail("integer overflow: "+std::to_string(a->i)+" "+o+" "+std::to_string(b->i));return z5::integer(r);}return z5::integer(zl_compute_op(d,*op,a->i,b->i));}
if(d==2){
    using F=int(*)(int,float,float,float*);

    static void* handle=[](){
        const char* path=getenv("ZL_GRAPHICS_BRIDGE");
        const char* home=getenv("HOME");

        std::string file=path?path:
            std::string(home?home:"")+
            "/.zl/graphics/bridge.so";

        return dlopen(file.c_str(),RTLD_NOW|RTLD_LOCAL);
    }();

    if(!handle)
        z5::fail("Metal bridge unavailable");

    static F fn=reinterpret_cast<F>(
        dlsym(handle,"zg_float_op")
    );

    if(!fn)
        z5::fail("Metal FP32 symbol missing");

    if(o!="+"&&o!="-"&&o!="*"&&o!="/"&&o!="%")
        z5::fail("Unsupported Metal FP32 operator");

    float result=0;

    if(fn(*op,(float)z5::num(a),
              (float)z5::num(b),&result)!=0)
        z5::fail("Metal FP32 operation failed");

    return z5::real(result);
}

if(d)z5::fail("FP32 backend unavailable");
double x=z5::num(a),y=z5::num(b);if(o=="+")return z5::real(x+y);if(o=="-")return z5::real(x-y);if(o=="*")return z5::real(x*y);if(o=="/")return z5::real(x/y);if(o=="%")return z5::real(std::fmod(x,y));z5::fail("Unknown operator");}
#include <dlfcn.h>
#include <algorithm>
// ZL_GRAPHICS_V1
#include <cstring>
#include <cstdint>
#include <limits>
#include <fstream>
namespace zg {
using namespace z5;
struct Buffer { std::vector<unsigned char> bytes; explicit Buffer(size_t n):bytes(n){} };
static std::map<long long,Buffer> buffers;
static long long next=1;
static Buffer& buf(V*v){auto i=buffers.find(asint(v));if(i==buffers.end())fail("Invalid buffer handle");return i->second;}
static size_t offset(V*v,size_t size,size_t n){auto i=asint(v);if(i<0||(unsigned long long)i>size||n>size-(size_t)i)fail("Buffer out of bounds");return (size_t)i;}
static void* bridge(){static void*h=[](){const char*home=getenv("HOME");const char*path=getenv("ZL_GRAPHICS_BRIDGE");return dlopen(path?path:(std::string(home?home:"")+"/.zl/graphics/bridge.so").c_str(),RTLD_NOW|RTLD_LOCAL);}();if(!h)fail("Metal/window bridge unavailable");return h;}
template<class F> static F symbol(const char*n){auto p=dlsym(bridge(),n);if(!p)fail("Graphics bridge symbol unavailable");return reinterpret_cast<F>(p);}
static V* call(const std::string&s,z5::VL&a){
 auto count=[&](size_t n){if(a.size()!=n)fail(s+": wrong argument count");};
 if(s=="buffer_alloc"||s=="malloc"){count(1);auto n=asint(a[0]);if(n<=0||n>536870912)fail("Invalid buffer size");auto h=next++;buffers.emplace(h,Buffer((size_t)n));return integer(h);}
 if(s=="buffer_free"||s=="free"){count(1);if(!buffers.erase(asint(a[0])))fail("Invalid buffer handle");return integer(0);}
 if(s=="buffer_size"||s=="sizeof_buffer"){count(1);return integer(buf(a[0]).bytes.size());}
 if(s=="buffer_address"){count(1);return integer((long long)(uintptr_t)buf(a[0]).bytes.data());}
 if(s=="buffer_write_u8"||s=="buffer_read_u8"||s=="buffer_write_f32"||s=="buffer_read_f32"||s=="buffer_write_i32"||s=="buffer_read_i32"){
 bool write=s.find("write")!=std::string::npos;count(write?3:2);auto&b=buf(a[0]).bytes;bool byte=s.find("u8")!=std::string::npos, fp=s.find("f32")!=std::string::npos;auto i=offset(a[1],b.size(),byte?1:4);
 if(write){if(byte){auto v=asint(a[2]);if(v<0||v>255)fail("u8 overflow");b[i]=(unsigned char)v;}else if(fp){float v=(float)num(a[2]);memcpy(b.data()+i,&v,4);}else{auto x=asint(a[2]);if(x<INT32_MIN||x>INT32_MAX)fail("i32 overflow");int32_t v=(int32_t)x;memcpy(b.data()+i,&v,4);}return integer(0);}
 if(byte)return integer(b[i]);if(fp){float v;memcpy(&v,b.data()+i,4);return real(v);}int32_t v;memcpy(&v,b.data()+i,4);return integer(v);}
 if(s=="buffer_fill"){count(2);auto&b=buf(a[0]).bytes;auto v=asint(a[1]);if(v<0||v>255)fail("u8 overflow");std::fill(b.begin(),b.end(),(unsigned char)v);return integer(0);}
 if(s=="metal_dispatch"){count(4);if(a[0]->k!=V::Text||a[1]->k!=V::Text||a[3]->k!=V::List)fail("Expected shader path, entry, thread count, buffer list");auto n=asint(a[2]);if(n<=0||n>INT32_MAX||a[3]->a.empty()||a[3]->a.size()>31)fail("Invalid dispatch dimensions");std::vector<void*> ptr;std::vector<size_t> len;for(auto v:a[3]->a){auto& b=buf(v).bytes;ptr.push_back(b.data());len.push_back(b.size());}auto f=symbol<int(*)(const char*,const char*,size_t,void**,size_t*,size_t)>("zg_dispatch");if(f(a[0]->s.c_str(),a[1]->s.c_str(),n,ptr.data(),len.data(),ptr.size()))fail("Metal dispatch failed");return integer(0);}
 if(s=="window_open"){count(3);auto w=asint(a[0]),h=asint(a[1]);if(w<=0||h<=0||w>8192||h>8192||a[2]->k!=V::Text)fail("Invalid window");if(symbol<int(*)(int,int,const char*)>("zg_open")(w,h,a[2]->s.c_str()))fail("Window creation failed");return integer(0);}
 if(s=="window_running"){count(0);return integer(symbol<int(*)()>("zg_running")());}
 if(s=="window_present"){count(3);auto&b=buf(a[0]).bytes;auto w=asint(a[1]),h=asint(a[2]);if(w<=0||h<=0||w>8192||h>8192||b.size()!=(size_t)w*h*4)fail("Expected RGBA8 buffer");if(symbol<int(*)(void*,int,int)>("zg_present")(b.data(),w,h))fail("Present failed");return integer(0);}
 return nullptr;
}
}

// ZL_PARALLEL_V1
extern "C" Z5V* z5_parallel(long long d,Z5V* args){
 using namespace z5;
 if(d!=2)fail("Parallel GPU backend requires Metal");
 auto &a=args->a; if(a.size()!=5)fail("Invalid parallel arguments");
 auto n=asint(a[1]); if(n<0||n>INT32_MAX)fail("Invalid parallel count"); if(!n)return integer(0);
 std::vector<void*> ptr; std::vector<size_t> len; std::vector<uint32_t> sizes, caps;
 for(auto v:a[2]->a){auto &b=zg::buf(v).bytes;for(auto p:ptr)if(p==b.data())fail("Aliased parallel buffers");ptr.push_back(b.data());len.push_back(b.size());sizes.push_back((uint32_t)b.size());}
 auto &types=a[4]->s; if(types.size()!=a[3]->a.size())fail("Invalid parallel captures");
 for(size_t i=0;i<types.size();i++){uint32_t bits=0;if(types[i]=='i'){auto x=asint(a[3]->a[i]);if(x<INT32_MIN||x>INT32_MAX)fail("GPU integer capture overflow");int32_t y=(int32_t)x;memcpy(&bits,&y,4);}else{float x=(float)num(a[3]->a[i]);memcpy(&bits,&x,4);}caps.push_back(bits);}
 if(caps.empty())caps.push_back(0);int32_t err=0;
 ptr.push_back(sizes.data());len.push_back(sizes.size()*4);ptr.push_back(caps.data());len.push_back(caps.size()*4);ptr.push_back(&err);len.push_back(4);
 auto f=zg::symbol<int(*)(const char*,size_t,void**,size_t*,size_t)>("zg_parallel_source");
 if(f(a[0]->s.c_str(),(size_t)n,ptr.data(),len.data(),ptr.size()))fail("Metal parallel dispatch failed");if(err)fail("GPU buffer out of bounds or unaligned write");return integer(0);
}


// ZL_RE_V1 — built-in text helpers and regex engine used by the internal `re` library
#include <regex>
namespace zre {
using namespace z5;
// UTF-8: byte offset -> character index, character index -> byte offset
static long long chars_before(const std::string& s,size_t byte){long long n=0;for(size_t i=0;i<byte&&i<s.size();i++)if(((unsigned char)s[i]&0xC0)!=0x80)n++;return n;}
static long long char_count(const std::string& s){return chars_before(s,s.size());}
static size_t byte_of(const std::string& s,long long ch){size_t i=0;long long n=0;while(i<s.size()){if(((unsigned char)s[i]&0xC0)!=0x80){if(n==ch)return i;n++;}i++;}return s.size();}
static size_t char_len_at(const std::string& s,size_t i){size_t j=i+1;while(j<s.size()&&((unsigned char)s[j]&0xC0)==0x80)j++;return j-i;}
static std::string str(V* v,const std::string& who){if(!v||v->k!=V::Text)fail(who+": text (string) expected");return v->s;}
static V* list_of(){return make(V::List);}

static const std::regex& compile(const std::string& pattern){
 static std::map<std::string,std::regex> cache;
 auto i=cache.find(pattern);if(i!=cache.end())return i->second;
 try{return cache.emplace(pattern,std::regex(pattern,std::regex::ECMAScript)).first->second;}
 catch(std::regex_error& e){fail("Invalid regex \""+pattern+"\": "+e.what());}
}
// first match at or after byte `from`; returns false if none
static bool search_from(const std::string& s,size_t from,const std::regex& r,std::smatch& m){
 auto flags=from?std::regex_constants::match_prev_avail:std::regex_constants::match_default;
 return std::regex_search(s.begin()+from,s.end(),m,r,flags);
}
static size_t start_byte(const std::string& s,const std::smatch& m){return (size_t)(m[0].first-s.begin());}

static V* call(const std::string& name,z5::VL& a){
 auto count=[&](size_t n){if(a.size()!=n)fail(name+": expected "+std::to_string(n)+" argument(s)");};

 // ---- general helpers ----
 if(name=="len"){count(1);if(is_py(a[0]))return integer(zpy::length(a[0]));if(a[0]->k==V::Arr)return integer(((long long*)a[0]->i)[0]);if(a[0]->k==V::Text)return integer(char_count(a[0]->s));if(a[0]->k==V::List)return integer(a[0]->a.size());fail("len: text or list expected");}
 if(name=="typeof"){count(1);static const char* names[]={"none","int","float","string","array","object","namespace","array"};auto v=a[0];if(v->k==V::Obj||v->k==V::Arr)return text(type_name(v));return text(names[v->k]);}
 if(name=="append"){count(2);if(a[0]->k!=V::List)fail("append: list expected");a[0]->a.push_back(a[1]);return a[0];}
 if(name=="substr"){if(a.size()!=2&&a.size()!=3)fail("substr(text, start[, end])");const std::string s=str(a[0],"substr");long long n=char_count(s),b=asint(a[1]),e=a.size()==3?asint(a[2]):n;if(b<0)b=0;if(e>n)e=n;if(e<b)e=b;auto x=byte_of(s,b),y=byte_of(s,e);return text(s.substr(x,y-x));}

 if(name.rfind("__re_",0)!=0)return nullptr;
 std::string op=name.substr(5);

 // ---- regex ----
 if(op=="test"){count(2);const std::string s=str(a[0],"re.test");std::smatch m;return z5_bool(std::regex_search(s,m,compile(str(a[1],"re.test pattern"))));}

 if(op=="match"||op=="match_all"){
  count(2);auto& r=compile(str(a[1],"re."+op+" pattern"));bool all=op=="match_all";
  if(a[0]->k==V::List){
   auto out=list_of();auto& items=a[0]->a;
   for(size_t i=0;i<items.size();i++){std::string s=show(items[i]);std::smatch m;if(std::regex_search(s,m,r)){if(!all)return integer(i);out->a.push_back(integer(i));}}
   return all?out:integer(-1);
  }
  const std::string s=str(a[0],"re."+op);auto out=list_of();size_t from=0;std::smatch m;
  while(from<=s.size()&&search_from(s,from,r,m)){
   size_t b=start_byte(s,m);if(!all)return integer(chars_before(s,b));
   out->a.push_back(integer(chars_before(s,b)));
   size_t e=b+m[0].length();from=e>b?e:b+(b<s.size()?char_len_at(s,b):1);
  }
  return all?out:integer(-1);
 }

 if(op=="find"){count(2);const std::string s=str(a[0],"re.find");std::smatch m;if(std::regex_search(s,m,compile(str(a[1],"re.find pattern"))))return text(m[0].str());return text("");}

 if(op=="find_all"){
  count(2);const std::string s=str(a[0],"re.find_all");auto& r=compile(str(a[1],"re.find_all pattern"));auto out=list_of();
  for(std::sregex_iterator i(s.begin(),s.end(),r),end;i!=end;++i)if(i->length(0)>0)out->a.push_back(text(i->str()));
  return out;
 }

 if(op=="groups"){
  count(2);const std::string s=str(a[0],"re.groups");std::smatch m;auto out=list_of();
  if(std::regex_search(s,m,compile(str(a[1],"re.groups pattern"))))for(size_t i=1;i<m.size();i++)out->a.push_back(text(m[i].matched?m[i].str():""));
  return out;
 }

 if(op=="replace"){count(3);return text(std::regex_replace(str(a[0],"re.replace"),compile(str(a[1],"re.replace pattern")),str(a[2],"re.replace new text")));}

 if(op=="split"){
  count(2);const std::string s=str(a[0],"re.split");auto& r=compile(str(a[1],"re.split pattern"));auto out=list_of();size_t last=0;
  for(std::sregex_iterator i(s.begin(),s.end(),r),end;i!=end;++i){if(i->length(0)==0)continue;size_t b=i->position(0);out->a.push_back(text(s.substr(last,b-last)));last=b+i->length(0);}
  out->a.push_back(text(s.substr(last)));return out;
 }

 if(op=="tokenize"){
  count(2);const std::string s=str(a[0],"re.tokenize");
  if(a[1]->k!=V::List)fail("re.tokenize: rules must be a list like [[\"NUMBER\", \"\\d+\"], ...]");
  std::vector<std::pair<std::string,const std::regex*>> rules;
  for(auto rule:a[1]->a){
   if(rule->k!=V::List||rule->a.size()!=2)fail("re.tokenize: each rule must be [\"TYPE\", \"pattern\"]");
   rules.push_back({str(rule->a[0],"re.tokenize rule type"),&compile(str(rule->a[1],"re.tokenize rule pattern"))});
  }
  auto out=list_of();size_t pos=0;
  while(pos<s.size()){
   size_t best=0;std::string type;
   for(auto& rule:rules){
    std::smatch m;auto flags=std::regex_constants::match_continuous|(pos?std::regex_constants::match_prev_avail:std::regex_constants::match_default);
    if(std::regex_search(s.begin()+pos,s.end(),m,*rule.second,flags)&&(size_t)m[0].length()>best){best=m[0].length();type=rule.first;}
   }
   if(!best){best=char_len_at(s,pos);type="ERROR";}
   if(type!="SKIP"){
    auto args=list_of();args->a.push_back(text(type));args->a.push_back(text(s.substr(pos,best)));args->a.push_back(integer(chars_before(s,pos)));
    out->a.push_back(construct("ReToken",args));
   }
   pos+=best;
  }
  return out;
 }
 fail("Unknown re function: "+op);
}
}


// ZL_ZARGV_V1 — command line arguments and terminal input (global argv/argc + internal `zargv` library)
namespace zargv {
using namespace z5;
static std::vector<std::string> args;static std::vector<std::string> lines;static bool done=false;
static bool next_line(){std::string l;if(done||!std::getline(std::cin,l)){done=true;return false;}if(!l.empty()&&l.back()=='\r')l.pop_back();lines.push_back(l);return true;}
static V* strings(const std::vector<std::string>& v,size_t from=0){auto l=make(V::List);for(size_t i=from;i<v.size();i++)l->a.push_back(text(v[i]));return l;}
static bool given(z5::VL& a,size_t i){return a.size()>i&&a[i]&&a[i]->k!=V::Nil;}
static std::string opt(V* v){std::string s=show(v);if(s.rfind("-",0)!=0)s=(s.size()==1?"-":"--")+s;return s;}
static V* call(const std::string& name,z5::VL& a){
 if(name.rfind("__zargv_",0)!=0)return nullptr;std::string op=name.substr(8);
 if(op=="read_terminal"){
  if(!given(a,0)){while(next_line()){}std::string all;for(size_t i=0;i<lines.size();i++){if(i)all+="\n";all+=lines[i];}return text(all);}
  auto n=asint(a[0]);if(n<1)fail("zargv.read_terminal: satir numarasi 1'den baslar");
  while((long long)lines.size()<n&&next_line()){}return text((long long)lines.size()>=n?lines[n-1]:"");
 }
 if(op=="lines"){while(next_line()){}return strings(lines);}
 if(op=="args")return strings(args,1);
 if(op=="count")return integer(args.empty()?0:(long long)args.size()-1);
 if(op=="get"){auto i=asint(a[0]);if(i>=0&&(size_t)i<args.size())return text(args[i]);return given(a,1)?(V*)a[1]:text("");}
 if(op=="has"){auto f=opt(a[0]);for(size_t i=1;i<args.size();i++)if(args[i]==f||args[i].rfind(f+"=",0)==0)return z5_bool(1);return z5_bool(0);}
 if(op=="option"){auto f=opt(a[0]);for(size_t i=1;i<args.size();i++){if(args[i].rfind(f+"=",0)==0)return text(args[i].substr(f.size()+1));if(args[i]==f&&i+1<args.size()&&args[i+1].rfind("-",0)!=0)return text(args[i+1]);}return given(a,1)?(V*)a[1]:text("");}
 if(op=="command"){std::string c;for(size_t i=0;i<args.size();i++){if(i)c+=" ";c+=args[i];}return text(c);}
 if(op=="program"){std::string p=args.empty()?"":args[0];auto s=p.find_last_of('/');return text(s==std::string::npos?p:p.substr(s+1));}
 if(op=="env"){const char* v=std::getenv(show(a[0]).c_str());if(v)return text(v);return given(a,1)?(V*)a[1]:text("");}
 if(op=="piped")return z5_bool(!isatty(0));
 if(op=="error"){std::string m;for(auto v:a)m+=show(v);std::cerr<<m<<std::endl;return z5_nil();}
 if(op=="exit"){std::cout<<std::flush;std::exit(given(a,0)?(int)asint(a[0]):0);}
 fail("Unknown zargv function: "+op);
}
}
extern "C" void z5_setargs(long long argc,char** argv){
 for(long long i=0;i<argc;i++)zargv::args.push_back(argv[i]);
 z5::globals["argv"]=zargv::strings(zargv::args);z5::globals["argc"]=z5::integer(argc);
}


// ZL_ZASM_V1 — zasm("kod") / zasm_file("dosya.zl"): the assembly the ZL compiler makes for that code
namespace zasm {
using namespace z5;
static std::string compiler(){const char* e=std::getenv("ZL_COMPILER");if(e)return e;const char* h=std::getenv("HOME");std::string p=std::string(h?h:"")+"/bin/zl";if(access(p.c_str(),X_OK)==0)return p;return "zl";}
static V* build(const std::string& src,bool file){
 char dir[]="/tmp/zasmXXXXXX";if(!mkdtemp(dir))fail("zasm: gecici klasor olusturulamadi");
 std::string d=dir,in=file?src:d+"/kod.zl",out=d+"/kod.s";
 if(!file){std::ofstream f(in);f<<src<<"\n";}
 std::string msg;FILE* p=popen((quote(compiler())+" emit-asm "+quote(in)+" "+quote(out)+" 2>&1").c_str(),"r");
 if(p){char b[4096];size_t n;while((n=fread(b,1,sizeof b,p)))msg.append(b,n);}int st=p?pclose(p):-1;
 std::ifstream f(out);std::string code((std::istreambuf_iterator<char>(f)),{});
 std::remove(out.c_str());if(!file)std::remove(in.c_str());rmdir(d.c_str());
 if(st!=0||code.empty()){while(!msg.empty()&&msg.back()=='\n')msg.pop_back();fail("zasm: kod derlenemedi: "+(msg.empty()?std::string("zl derleyicisi bulunamadi (ZL_COMPILER ile yolunu verebilirsin)"):msg));}
 return text(code);
}
static V* call(const std::string& s,z5::VL& a){
 if(s=="zasm"||s=="z_asm"){if(a.size()!=1||a[0]->k!=V::Text)fail("zasm(kod): kod bir yazi (string) olmali, ornek: zasm(\"x = 1 + 2\")");return build(a[0]->s,false);}
 if(s=="zasm_file"){if(a.size()!=1||a[0]->k!=V::Text)fail("zasm_file(\"dosya.zl\")");std::ifstream t(a[0]->s);if(!t)fail("zasm_file: dosya bulunamadi: "+a[0]->s);return build(a[0]->s,true);}
 return nullptr;
}
}


// ZL_FILE_V1 — files and folders for the internal `f` library
#include <filesystem>
#include <set>
namespace zfile {
using namespace z5;
namespace fs=std::filesystem;
struct Handle{FILE* fp=nullptr;bool bin=false,reading=false,writing=false;std::string enc,path;};
static std::map<long long,Handle> open_files;static long long next_id=1;
static std::string norm_enc(std::string e){std::string r;for(char c:e)if(c!='-'&&c!='_'&&c!=' ')r+=(char)std::tolower((unsigned char)c);
 if(r=="utf8"||r=="utff8"||r.empty())return "utf8";if(r=="ascii"||r=="usascii")return "ascii";
 if(r=="latin1"||r=="iso88591"||r=="cp1252"||r=="windows1252")return "latin1";
 if(r=="iso88599"||r=="latin5"||r=="cp1254"||r=="windows1254"||r=="turkish")return "turkish";
 fail("f.open: bilinmeyen encoding '"+e+"'. Secenekler: UTF-8, ASCII, LATIN-1, ISO-8859-9 (Turkce)");}
static const unsigned tr_bytes[6]={0xD0,0xF0,0xDD,0xFD,0xDE,0xFE};static const unsigned tr_codes[6]={0x11E,0x11F,0x130,0x131,0x15E,0x15F};
static void put_utf8(std::string& o,unsigned u){if(u<0x80)o+=(char)u;else if(u<0x800){o+=(char)(0xC0|(u>>6));o+=(char)(0x80|(u&63));}else{o+=(char)(0xE0|(u>>12));o+=(char)(0x80|((u>>6)&63));o+=(char)(0x80|(u&63));}}
static std::string decode(const std::string& b,const std::string& enc){
 if(enc=="utf8")return b;std::string o;
 for(unsigned char c:b){unsigned u=c;if(enc=="ascii"&&c>127)u='?';if(enc=="turkish")for(int i=0;i<6;i++)if(c==tr_bytes[i])u=tr_codes[i];put_utf8(o,u);}
 return o;}
static std::string encode(const std::string& s,const std::string& enc){
 if(enc=="utf8")return s;std::string o;
 for(size_t i=0;i<s.size();){unsigned char c=s[i];unsigned u;size_t n=1;
  if(c<0x80)u=c;else if((c>>5)==6&&i+1<s.size()){u=((c&31)<<6)|(s[i+1]&63);n=2;}else if((c>>4)==14&&i+2<s.size()){u=((c&15)<<12)|((s[i+1]&63)<<6)|(s[i+2]&63);n=3;}else{u='?';while(i+n<s.size()&&((unsigned char)s[i+n]&0xC0)==0x80)n++;}
  i+=n;int out=-1;if(enc=="ascii")out=u<128?(int)u:'?';else{if(u<256)out=(int)u;if(enc=="turkish"){for(int k=0;k<6;k++){if(u==tr_codes[k])out=(int)tr_bytes[k];if(u==tr_bytes[k])out='?';}}if(out<0)out='?';}
  o+=(char)out;}
 return o;}
static Handle& handle(V* id){auto i=open_files.find(asint(id));if(i==open_files.end()||!i->second.fp)fail("f: dosya kapali ya da gecersiz (once f.open kullan)");return i->second;}
static std::string read_all(FILE* fp){std::string s;char b[65536];size_t n;while((n=fread(b,1,sizeof b,fp)))s.append(b,n);return s;}
static V* bytes_list(const std::string& s){auto l=make(V::List);for(unsigned char c:s)l->a.push_back(integer(c));return l;}
static std::string to_bytes(V* v){if(v->k==V::Text)return v->s;if(v->k!=V::List)fail("f: yazilacak veri yazi veya sayi listesi olmali");std::string s;for(auto e:v->a){auto x=asint(e);if(x<0||x>255)fail("f: bayt 0-255 arasinda olmali");s+=(char)x;}return s;}
static std::string path_of(V* v){std::string p=show(v);if(p.empty())fail("f: dosya yolu bos olamaz");if(p[0]=='~'){const char* h=std::getenv("HOME");if(h)p=h+p.substr(1);}return p;}
static bool given(z5::VL& a,size_t i){return a.size()>i&&a[i]&&a[i]->k!=V::Nil;}
static int shell(const std::string& c){int r=system(c.c_str());return r<0?1:WIFEXITED(r)?WEXITSTATUS(r):1;}

static V* call(const std::string& name,z5::VL& a){
 if(name.rfind("__f_",0)!=0)return nullptr;std::string op=name.substr(4);
 auto need=[&](size_t n){if(a.size()<n)fail("f."+op+": eksik arguman");};
 // ---- open files ----
 if(op=="open"){
  need(1);std::string p=path_of(a[0]),mode=given(a,1)?show(a[1]):"r",enc=norm_enc(given(a,2)?show(a[2]):"UTF-8");
  std::string m;for(char c:mode)if(c!=' ')m+=(char)std::tolower((unsigned char)c);if(m=="add")m="a";if(m=="addb"||m=="badd")m="ab";
  if(m=="br")m="rb";if(m=="bw")m="wb";if(m=="ba")m="ab";
  static const std::set<std::string> ok={"r","w","a","rb","wb","ab","r+","w+","a+"};
  if(!ok.count(m))fail("f.open: bilinmeyen mod '"+mode+"'. Secenekler: r (oku), w (yaz), a / add (sona ekle), rb, wb, ab (bayt)");
  Handle h;h.path=p;h.enc=enc;h.bin=m.find('b')!=std::string::npos;h.reading=m[0]=='r'||m.find('+')!=std::string::npos;h.writing=m[0]!='r'||m.find('+')!=std::string::npos;
  if(m[0]!='r'){auto parent=fs::path(p).parent_path();if(!parent.empty())fs::create_directories(parent);}
  std::string cm=m;if(cm.find('b')==std::string::npos)cm+="b";
  h.fp=std::fopen(p.c_str(),cm.c_str());
  if(!h.fp){if(m[0]=='r'&&!fs::exists(p))fail("f.open: dosya bulunamadi: "+p);fail("f.open: dosya acilamadi: "+p);}
  auto id=next_id++;open_files[id]=h;return integer(id);
 }
 if(op=="read"){need(1);auto& h=handle(a[0]);if(!h.reading)fail("f: dosya okuma icin acilmadi (mod 'r' kullan)");
  std::string s;if(given(a,1)){auto n=asint(a[1]);if(n<0)fail("f.read: sayi negatif olamaz");s.resize((size_t)n);s.resize(fread(&s[0],1,(size_t)n,h.fp));}else s=read_all(h.fp);
  return h.bin?bytes_list(s):text(decode(s,h.enc));}
 if(op=="readline"){need(1);auto& h=handle(a[0]);if(!h.reading)fail("f: dosya okuma icin acilmadi");std::string s;int c;while((c=fgetc(h.fp))!=EOF&&c!='\n')s+=(char)c;if(!s.empty()&&s.back()=='\r')s.pop_back();return text(decode(s,h.enc));}
 if(op=="lines"){need(1);auto& h=handle(a[0]);if(!h.reading)fail("f: dosya okuma icin acilmadi");auto s=decode(read_all(h.fp),h.enc);auto l=make(V::List);size_t st=0;
  while(st<s.size()){auto e=s.find('\n',st);if(e==std::string::npos)e=s.size();auto line=s.substr(st,e-st);if(!line.empty()&&line.back()=='\r')line.pop_back();l->a.push_back(text(line));st=e+1;}return l;}
 if(op=="eof"){need(1);auto& h=handle(a[0]);int c=fgetc(h.fp);if(c==EOF)return z5_bool(1);ungetc(c,h.fp);return z5_bool(0);}
 if(op=="write"){need(2);auto& h=handle(a[0]);if(!h.writing)fail("f: dosya yazma icin acilmadi (mod 'w' veya 'a' kullan)");
  std::string b=h.bin?to_bytes(a[1]):encode(a[1]->k==V::Text?a[1]->s:show(a[1]),h.enc);
  if(fwrite(b.data(),1,b.size(),h.fp)!=b.size())fail("f.write: yazilamadi: "+h.path);return integer((long long)b.size());}
 if(op=="close"){need(1);auto i=open_files.find(asint(a[0]));if(i!=open_files.end()){if(i->second.fp)std::fclose(i->second.fp);open_files.erase(i);}return z5_nil();}
 // ---- quick helpers ----
 if(op=="readfile"){need(1);auto p=path_of(a[0]);FILE* fp=std::fopen(p.c_str(),"rb");if(!fp)fail("f.read: dosya bulunamadi: "+p);auto s=read_all(fp);std::fclose(fp);return text(decode(s,norm_enc(given(a,1)?show(a[1]):"UTF-8")));}
 if(op=="writefile"||op=="appendfile"){need(2);auto p=path_of(a[0]);auto parent=fs::path(p).parent_path();if(!parent.empty())fs::create_directories(parent);
  FILE* fp=std::fopen(p.c_str(),op=="writefile"?"wb":"ab");if(!fp)fail("f: yazilamadi: "+p);auto b=encode(show(a[1]),norm_enc(given(a,2)?show(a[2]):"UTF-8"));fwrite(b.data(),1,b.size(),fp);std::fclose(fp);return z5_nil();}
 // ---- files and folders ----
 if(op=="create"){need(1);auto p=path_of(a[0]);if(fs::exists(p))return z5_bool(0);auto parent=fs::path(p).parent_path();if(!parent.empty())fs::create_directories(parent);FILE* fp=std::fopen(p.c_str(),"wb");if(!fp)fail("f.create: olusturulamadi: "+p);std::fclose(fp);return z5_bool(1);}
 if(op=="mkdir"){need(1);auto p=path_of(a[0]);return z5_bool(fs::create_directories(p));}
 if(op=="delete"){need(1);auto p=path_of(a[0]);if(!fs::exists(fs::symlink_status(p)))return z5_bool(0);
  if(fs::is_directory(fs::symlink_status(p))&&!fs::is_empty(p)){if(!(given(a,1)&&z5_truth(a[1])))fail("f.delete: klasor bos degil: "+p+"  (icindekilerle silmek icin: f.delete(yol, true))");fs::remove_all(p);return z5_bool(1);}
  return z5_bool(fs::remove(p));}
 if(op=="exists"){need(1);return z5_bool(fs::exists(path_of(a[0])));}
 if(op=="isdir"){need(1);return z5_bool(fs::is_directory(path_of(a[0])));}
 if(op=="size"){need(1);auto p=path_of(a[0]);if(!fs::is_regular_file(p))fail("f.size: dosya bulunamadi: "+p);return integer((long long)fs::file_size(p));}
 if(op=="list"){auto p=given(a,0)?path_of(a[0]):std::string(".");if(!fs::is_directory(p))fail("f.list: klasor bulunamadi: "+p);std::vector<std::string> names;for(auto& e:fs::directory_iterator(p))names.push_back(e.path().filename().string());std::sort(names.begin(),names.end());auto l=make(V::List);for(auto& n:names)l->a.push_back(text(n));return l;}
 if(op=="copy"){need(2);auto s=path_of(a[0]),d=path_of(a[1]);if(!fs::exists(s))fail("f.copy: bulunamadi: "+s);if(fs::exists(d))fail("f.copy: hedef zaten var: "+d);fs::copy(s,d,fs::copy_options::recursive);return z5_nil();}
 if(op=="move"){need(2);auto s=path_of(a[0]),d=path_of(a[1]);if(!fs::exists(s))fail("f.move: bulunamadi: "+s);if(fs::exists(d))fail("f.move: hedef zaten var: "+d);fs::rename(s,d);return z5_nil();}
 if(op=="zip"){need(1);fs::path p=fs::absolute(path_of(a[0]));if(!fs::exists(p))fail("f.zip: bulunamadi: "+p.string());
  while(!p.has_filename()&&p.has_parent_path())p=p.parent_path();
  fs::path out=given(a,1)&&!show(a[1]).empty()?fs::absolute(path_of(a[1])):fs::path(p.string()+".zip");
  if(fs::exists(out))fail("f.zip: zip dosyasi zaten var: "+out.string());
  if(shell("command -v zip >/dev/null 2>&1"))fail("f.zip: 'zip' programi bulunamadi");
  if(shell("cd "+quote(p.parent_path().string())+" && zip -r -q -X "+quote(out.string())+" "+quote(p.filename().string())))fail("f.zip: ziplenemedi: "+p.string());
  return text(out.string());}
 if(op=="unzip"){need(1);fs::path p=fs::absolute(path_of(a[0]));if(!fs::is_regular_file(p))fail("f.unzip: zip dosyasi bulunamadi: "+p.string());
  fs::path dest=given(a,1)&&!show(a[1]).empty()?fs::absolute(path_of(a[1])):p.parent_path()/p.stem();
  if(shell("command -v unzip >/dev/null 2>&1"))fail("f.unzip: 'unzip' programi bulunamadi");
  if(shell("unzip -q -n "+quote(p.string())+" -d "+quote(dest.string())))fail("f.unzip: acilamadi: "+p.string());
  return text(dest.string());}
 fail("Unknown f function: "+op);
}
}


// ZL_FILE_V2 — `f` is built into the language (no import), File objects, for-in iteration, range()
namespace zfile2 {
using namespace z5;
static V* file_obj(V* id,const std::string& path,const std::string& mode){auto o=make(V::Obj);o->s="File";o->fields["__fid"]=id;o->fields["path"]=text(path);o->fields["mode"]=text(mode);return o;}
static V* strings(std::vector<std::string> v){std::sort(v.begin(),v.end());auto l=make(V::List);for(auto& x:v)l->a.push_back(text(x));return l;}
static V* ns_method(const std::string& m,z5::VL& a){
 if(m=="files"){std::string p=a.empty()?".":zfile::path_of(a[0]);if(!zfile::fs::is_directory(p))fail("f.files: folder not found: "+p);
  std::vector<std::string> out;for(auto& e:zfile::fs::directory_iterator(p))if(e.is_regular_file())out.push_back((zfile::fs::path(p)/e.path().filename()).string());return strings(out);}
 if(m=="folders"){std::string p=a.empty()?".":zfile::path_of(a[0]);if(!zfile::fs::is_directory(p))fail("f.folders: folder not found: "+p);
  std::vector<std::string> out;for(auto& e:zfile::fs::directory_iterator(p))if(e.is_directory())out.push_back((zfile::fs::path(p)/e.path().filename()).string());return strings(out);}
 if(m=="savearray"){if(a.size()!=2||a[1]->k!=V::Arr)fail("f.savearray(path, array): array must be floats or ints");auto p=zfile::path_of(a[0]);auto parent=zfile::fs::path(p).parent_path();if(!parent.empty())zfile::fs::create_directories(parent);
  FILE* fp=std::fopen(p.c_str(),"wb");if(!fp)fail("f.savearray: cannot write "+p);auto q=(long long*)a[1]->i;fwrite("ZARR",1,4,fp);fwrite(q,8,(size_t)q[0]+2,fp);std::fclose(fp);return z5_nil();}
 if(m=="loadarray"){if(a.size()!=1)fail("f.loadarray(path)");auto p=zfile::path_of(a[0]);FILE* fp=std::fopen(p.c_str(),"rb");if(!fp)fail("f.loadarray: file not found: "+p);char mg[4];long long h[2];
  if(fread(mg,1,4,fp)!=4||std::memcmp(mg,"ZARR",4)||fread(h,8,2,fp)!=2||h[0]<0||(h[1]!=1&&h[1]!=2)){std::fclose(fp);fail("f.loadarray: not an array file: "+p);}
  auto q=z5_arr_new(h[0],h[1]);if(fread(q+2,8,(size_t)h[0],fp)!=(size_t)h[0]){std::fclose(fp);fail("f.loadarray: file is cut short: "+p);}std::fclose(fp);return z5_arr_box(q);}
 static const std::map<std::string,std::string> ops={{"open","open"},{"create","create"},{"delete","delete"},{"zip","zip"},{"unzip","unzip"},{"list","list"},{"read","readfile"},{"write","writefile"},{"append","appendfile"},{"exists","exists"},{"isdir","isdir"},{"size","size"},{"mkdir","mkdir"},{"copy","copy"},{"move","move"}};
 auto i=ops.find(m);if(i==ops.end())fail("f."+m+" does not exist. Available: open, create, delete, zip, unzip, list, files, folders, read, write, append, exists, isdir, size, mkdir, copy, move, savearray, loadarray");
 auto r=zfile::call("__f_"+i->second,a);
 if(m=="open")return file_obj(r,show(a[0]),a.size()>1&&a[1]&&a[1]->k!=V::Nil?show(a[1]):"r");
 return r;
}
static V* obj_method(V* o,const std::string& m,z5::VL& a){
 static const std::set<std::string> ok={"read","readline","lines","write","eof","close"};
 if(!ok.count(m))fail("File has no method '"+m+"'. Available: read, readline, lines, write, eof, close");
 z5::VL b{o->fields["__fid"]};b.insert(b.end(),a.begin(),a.end());return zfile::call("__f_"+m,b);
}
static V* builtin(const std::string& s,z5::VL& a){
 if(!z5::funcs.count(s)){
  auto one=[&](){if(a.size()!=1)fail(s+"() needs one argument");return num(a[0]);};
  if(s=="floats"||s=="ints"){if(a.size()!=1)fail(s+"(n) needs the number of items");return z5_arr_box(z5_arr_new(asint(a[0]),s=="floats"?1:2));}
  if(s=="copy"&&a.size()==1&&a[0]->k==V::Arr)return z5_arr_box(z5_arr_copy((long long*)a[0]->i));
  if(s=="exp")return real(std::exp(one()));if(s=="ln")return real(std::log(one()));if(s=="sqrt")return real(std::sqrt(one()));
  if(s=="tanh")return real(std::tanh(one()));if(s=="floor")return real(std::floor(one()));
  if(s=="abs"){if(a.size()==1&&a[0]->k==V::Int)return integer(a[0]->i<0?-a[0]->i:a[0]->i);return real(std::fabs(one()));}
  if(s=="rand"){long long b=z5_rand();double d;std::memcpy(&d,&b,8);return real(d);}
  if(s=="randn"){long long b=z5_randn();double d;std::memcpy(&d,&b,8);return real(d);}
  if(s=="seed"){z5_seed(asint(a.at(0)));return z5_nil();}
  if(s=="chr"){std::string o;long long u=asint(a.at(0));if(u<0||u>0x10FFFF)fail("chr: invalid code");if(u<0x80)o+=(char)u;else if(u<0x800){o+=(char)(0xC0|(u>>6));o+=(char)(0x80|(u&63));}else if(u<0x10000){o+=(char)(0xE0|(u>>12));o+=(char)(0x80|((u>>6)&63));o+=(char)(0x80|(u&63));}else{o+=(char)(0xF0|(u>>18));o+=(char)(0x80|((u>>12)&63));o+=(char)(0x80|((u>>6)&63));o+=(char)(0x80|(u&63));}return text(o);}
  if(s=="ord"){auto t=show(a.at(0));if(t.empty())fail("ord: empty text");unsigned char c=t[0];long long u=c;int n=0;if(c>=0xF0){u=c&7;n=3;}else if(c>=0xE0){u=c&15;n=2;}else if(c>=0xC0){u=c&31;n=1;}for(int i=1;i<=n&&i<(int)t.size();i++)u=(u<<6)|(t[i]&63);return integer(u);}
  if(s=="replace"){if(a.size()!=3)fail("replace(text, old, new)");auto t=show(a[0]),o=show(a[1]),w=show(a[2]);if(o.empty())return text(t);std::string r;size_t i=0,j;while((j=t.find(o,i))!=std::string::npos){r+=t.substr(i,j-i)+w;i=j+o.size();}r+=t.substr(i);return text(r);}
  if(s=="bytes"){auto t=show(a.at(0));auto p=z5_arr_new((long long)t.size(),2);for(size_t i=0;i<t.size();i++)p[2+i]=(unsigned char)t[i];return z5_arr_box(p);}
  if(s=="text_of"){if(a.empty()||a[0]->k!=V::Arr)fail("text_of(ints, start, end) needs an ints array of bytes");auto p=(long long*)a[0]->i;long long b=a.size()>1?asint(a[1]):0,e=a.size()>2?asint(a[2]):p[0];if(b<0)b=0;if(e>p[0])e=p[0];std::string o;for(long long i=b;i<e;i++)o+=(char)(p[2+i]&255);return text(o);}
 }
 if(s=="__iter"){auto v=a.at(0);
  if(v->k==V::List){auto l=make(V::List);l->a=v->a;return l;}if(v->k==V::Arr){auto l=make(V::List);for(long long i=0;i<((long long*)v->i)[0];i++)l->a.push_back(z5_arr_get(v,i));return l;}
  if(v->k==V::Text){auto l=make(V::List);for(size_t i=0;i<v->s.size();){size_t j=i+1;while(j<v->s.size()&&((unsigned char)v->s[j]&0xC0)==0x80)j++;l->a.push_back(text(v->s.substr(i,j-i)));i=j;}return l;}
  if(v->k==V::Obj&&v->fields.count("__fid")){z5::VL b{v->fields["__fid"]};return zfile::call("__f_lines",b);}
  if(is_py(v))return zpy::tolist(v);
  fail(std::string("for-in cannot loop over ")+type_name(v)+" (use a list, a string, a file or range(n))");}
 if(s=="range"){if(a.empty()||a.size()>3)fail("range(end) / range(start, end) / range(start, end, step)");
  long long b=a.size()>1?asint(a[0]):0,e=asint(a[a.size()>1?1:0]),st=a.size()>2?asint(a[2]):1;if(!st)fail("range: step cannot be 0");
  if((e-b)/st>50000000)fail("range: too many numbers");auto l=make(V::List);for(long long i=b;st>0?i<e:i>e;i+=st)l->a.push_back(integer(i));return l;}
 return nullptr;
}
}


// ZL_MEDIA_V1 — byte pipes to other programs (ffmpeg), byte files, and main-program variables
namespace zmedia {
using namespace z5;
static std::map<long long,FILE*> pipes;static long long next_pipe=1;
static long long* arr_of(V* v,long long kind,const std::string& who){if(!v||v->k!=V::Arr)fail(who+": expected an ints array");auto p=(long long*)v->i;if(p[1]!=kind)fail(who+": expected an ints array");return p;}
static V* call(const std::string& s,z5::VL& a){
 if(s.rfind("__media_",0)!=0&&s.rfind("__mp_",0)!=0&&s!="__main_var"&&s!="__qml_run")return nullptr;
 // native player window (~/.zl/media/player.so, built from player.mm on macOS)
 if(s.rfind("__mp_",0)==0){
  static void* lib=[](){const char* e=std::getenv("ZL_MEDIA_PLAYER");const char* home=std::getenv("HOME");std::string path=e?e:std::string(home?home:"")+"/.zl/media/player.so";return dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL);}();
  if(s=="__mp_ok")return z5_bool(lib!=nullptr);
  if(!lib)fail("media player window is not built (run install.sh on macOS)");
  auto sym=[&](const char* n){void* p=dlsym(lib,n);if(!p)fail(std::string("media player window: missing ")+n);return p;};
  if(s=="__mp_open")return integer(reinterpret_cast<int(*)(int,int,const char*)>(sym("zg_media_open"))((int)asint(a.at(0)),(int)asint(a.at(1)),show(a.at(2)).c_str()));
  if(s=="__mp_open_av")return integer(reinterpret_cast<int(*)(const char*,const char*,int,int,int)>(sym("zg_media_open_av"))(show(a.at(0)).c_str(),show(a.at(1)).c_str(),z5_truth(a.at(2))?1:0,(int)asint(a.at(3)),(int)asint(a.at(4))));
  if(s=="__mp_set_ai")return integer(reinterpret_cast<int(*)(int,int,int)>(sym("zg_media_set_ai"))(z5_truth(a.at(0))?1:0,(int)asint(a.at(1)),(int)asint(a.at(2))));
  if(s=="__mp_frame"){auto& b=zg::buf(a.at(0)).bytes;return integer(reinterpret_cast<int(*)(void*,int,int)>(sym("zg_media_frame"))(b.data(),(int)asint(a.at(1)),(int)asint(a.at(2))));}
  if(s=="__mp_audio")return integer(reinterpret_cast<int(*)(const char*)>(sym("zg_media_audio"))(show(a.at(0)).c_str()));
  if(s=="__mp_play")return integer(reinterpret_cast<int(*)(int)>(sym("zg_media_play"))(z5_truth(a.at(0))?1:0));
  if(s=="__mp_audio_playing")return integer(reinterpret_cast<int(*)()>(sym("zg_media_audio_playing"))());
  if(s=="__mp_time")return real(reinterpret_cast<double(*)()>(sym("zg_media_time"))());
  if(s=="__mp_seek")return integer(reinterpret_cast<int(*)(double)>(sym("zg_media_seek"))(num(a.at(0))));
  if(s=="__mp_seek_target")return real(reinterpret_cast<double(*)()>(sym("zg_media_seek_target"))());
  if(s=="__mp_duration")return integer(reinterpret_cast<int(*)(double)>(sym("zg_media_duration"))(num(a.at(0))));
  if(s=="__mp_set_time")return integer(reinterpret_cast<int(*)(double)>(sym("zg_media_set_time"))(num(a.at(0))));
  if(s=="__mp_poll")return integer(reinterpret_cast<int(*)()>(sym("zg_media_poll"))());
  if(s=="__mp_close")return integer(reinterpret_cast<int(*)()>(sym("zg_media_close"))());
  fail("Unknown media player function: "+s);
 }
 if(s=="__qml_run"){std::string src=show(a.at(0)),out;
  // {{name}} -> the value of a ZL variable (text is quoted for QML when used inside quotes by you)
  size_t i=0;while(i<src.size()){if(src.compare(i,2,"{{")==0){size_t e=src.find("}}",i+2);if(e!=std::string::npos){std::string n=src.substr(i+2,e-i-2);while(!n.empty()&&n.front()==' ')n.erase(0,1);while(!n.empty()&&n.back()==' ')n.pop_back();
     if(main_env&&main_env->count(n)){out+=show(main_env->at(n));i=e+2;continue;}}}out+=src[i++];}
  if(out.find("import Qt")==std::string::npos)out="import QtQuick\nimport QtQuick.Controls\nimport QtQuick.Layouts\n"+out;
  std::string qml;const char* cands[]={"/opt/homebrew/opt/qt/bin/qml","/usr/local/opt/qt/bin/qml","/opt/homebrew/bin/qml","/usr/local/bin/qml","/usr/lib/qt6/bin/qml","/usr/bin/qml6"};
  if(const char* e=getenv("ZL_QML"))qml=e;if(qml.empty())for(auto c:cands)if(access(c,X_OK)==0){qml=c;break;}
  if(qml.empty()){FILE* p=popen("command -v qml 2>/dev/null","r");char b[512]={};if(p){if(fgets(b,sizeof b,p))qml=b;pclose(p);}while(!qml.empty()&&(qml.back()=='\n'||qml.back()=='\r'))qml.pop_back();}
  if(qml.empty()){std::fprintf(stderr,"ZL: qml { } needs Qt's qml runtime. Install it once with:  brew install qt\n");return z5::integer(-1);}
  char tmpl[]="/tmp/zl-qml-XXXXXX";int fd=mkstemp(tmpl);if(fd<0)fail("qml: cannot write a temporary file");close(fd);std::string file=std::string(tmpl)+".qml";std::rename(tmpl,file.c_str());
  {FILE* f=std::fopen(file.c_str(),"w");if(!f)fail("qml: cannot write "+file);std::fwrite(out.data(),1,out.size(),f);std::fclose(f);}
  std::fflush(stdout);std::string cmd="'"+qml+"' '"+file+"'";int r=std::system(cmd.c_str());std::remove(file.c_str());return z5::integer(WIFEXITED(r)?WEXITSTATUS(r):-1);}
if(s=="__main_var"){auto n=show(a.at(0));if(main_env&&main_env->count(n))return main_env->at(n);return z5_nil();}
 if(s=="__media_popen"){auto cmd=show(a.at(0));auto mode=a.size()>1?show(a[1]):std::string("r");std::fflush(stdout);FILE* fp=popen(cmd.c_str(),mode=="w"?"w":"r");if(!fp)fail("media: cannot start: "+cmd);auto h=next_pipe++;pipes[h]=fp;return integer(h);}
 if(s=="__media_close"){auto i=pipes.find(asint(a.at(0)));if(i==pipes.end())return integer(-1);int r=pclose(i->second);pipes.erase(i);return integer(r<0?-1:WIFEXITED(r)?WEXITSTATUS(r):128);}
 if(s=="__media_readinto"){auto i=pipes.find(asint(a.at(0)));if(i==pipes.end())fail("media: pipe is closed");auto p=arr_of(a.at(1),2,"media read");long long off=asint(a.at(2)),n=asint(a.at(3));if(off<0||n<0||off+n>p[0])fail("media read: out of range");
  std::vector<unsigned char> b((size_t)n);size_t got=0;while(got<(size_t)n){size_t r=fread(b.data()+got,1,(size_t)n-got,i->second);if(!r)break;got+=r;}for(size_t j=0;j<got;j++)p[2+off+j]=b[j];return integer((long long)got);}
 if(s=="__media_writefrom"){auto i=pipes.find(asint(a.at(0)));if(i==pipes.end())fail("media: pipe is closed");auto p=arr_of(a.at(1),2,"media write");long long off=asint(a.at(2)),n=asint(a.at(3));if(off<0||n<0||off+n>p[0])fail("media write: out of range");
  std::vector<unsigned char> b((size_t)n);for(long long j=0;j<n;j++)b[j]=(unsigned char)p[2+off+j];return integer((long long)fwrite(b.data(),1,(size_t)n,i->second));}
 if(s=="__media_readfile"){auto path=show(a.at(0));FILE* fp=std::fopen(path.c_str(),"rb");if(!fp)fail("media: file not found: "+path);std::string d;char buf[65536];size_t r;while((r=fread(buf,1,sizeof buf,fp)))d.append(buf,r);std::fclose(fp);auto p=z5_arr_new((long long)d.size(),2);for(size_t j=0;j<d.size();j++)p[2+j]=(unsigned char)d[j];return z5_arr_box(p);}
 if(s=="__media_readfile_head"){auto path=show(a.at(0));auto p=z5_arr_new(16,2);FILE* fp=std::fopen(path.c_str(),"rb");if(fp){unsigned char b[16]={};size_t r=fread(b,1,16,fp);std::fclose(fp);for(size_t j=0;j<r;j++)p[2+j]=b[j];}return z5_arr_box(p);}
 if(s=="__media_writefile"){auto path=show(a.at(0));auto p=arr_of(a.at(1),2,"media write file");long long n=a.size()>2?asint(a[2]):p[0];bool app=a.size()>3&&z5_truth(a[3]);if(n<0||n>p[0])fail("media write file: bad size");
  {auto parent=zfile::fs::path(path).parent_path();std::error_code ec;if(!parent.empty())zfile::fs::create_directories(parent,ec);}
  FILE* fp=std::fopen(path.c_str(),app?"ab":"wb");if(!fp)fail("media: cannot write "+path+" (check the folder name and permissions)");std::vector<unsigned char> b((size_t)n);for(long long j=0;j<n;j++)b[j]=(unsigned char)p[2+j];fwrite(b.data(),1,(size_t)n,fp);std::fclose(fp);return z5_nil();}
 if(s=="__media_now"){static auto t0=std::chrono::steady_clock::now();return real(std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count());}
 if(s=="__media_sleep"){double d=num(a.at(0));if(d>0)usleep((useconds_t)(d*1e6));return z5_nil();}
 // read one whole frame from a pipe straight into a graphics buffer (no copies through ZL)
 if(s=="__media_pipe_to_buffer"){auto i=pipes.find(asint(a.at(0)));if(i==pipes.end())fail("media: pipe is closed");auto& b=zg::buf(a.at(1)).bytes;size_t got=0;while(got<b.size()){size_t r=fread(b.data()+got,1,b.size()-got,i->second);if(!r)break;got+=r;}return integer((long long)got);}
 // RGB numbers (ints) -> RGBA graphics buffer
 if(s=="__media_rgb_to_buffer"){auto p=arr_of(a.at(0),2,"media frame");auto& b=zg::buf(a.at(1)).bytes;size_t px=b.size()/4;if((size_t)p[0]<px*3)fail("media: frame is smaller than the buffer");for(size_t j=0;j<px;j++){b[4*j]=(unsigned char)p[2+3*j];b[4*j+1]=(unsigned char)p[2+3*j+1];b[4*j+2]=(unsigned char)p[2+3*j+2];b[4*j+3]=255;}return z5_nil();}
 if(s=="__media_run"){auto cmd=show(a.at(0));std::fflush(stdout);int r=system(cmd.c_str());return integer(r<0?-1:WIFEXITED(r)?WEXITSTATUS(r):128);}
 if(s=="__media_capture"){auto cmd=show(a.at(0));std::fflush(stdout);FILE* fp=popen(cmd.c_str(),"r");if(!fp)return text("");std::string o;char buf[4096];size_t r;while((r=fread(buf,1,sizeof buf,fp)))o.append(buf,r);pclose(fp);return text(o);}
 fail("Unknown media function: "+s);
}
}

// ZL_PYTHON_V1 — use Python libraries from ZL: py.import("numpy"), #import { py:numpy }
// A Python helper process runs next to the program; values travel as JSON lines.
// Python objects that are not plain numbers / text / lists stay in Python and ZL gets a handle.
namespace zpy {
using namespace z5;
static FILE* to_py=nullptr;static FILE* from_py=nullptr;static pid_t py_pid=0;
static const char* bridge=R"PY(
import sys, json, importlib, traceback
objs = {}
nid = [0]
import __main__
ns = __main__.__dict__
def enc(v):
    if v is None or isinstance(v, (bool, int, float, str)):
        if isinstance(v, float) and (v != v or v in (float("inf"), float("-inf"))): return str(v)
        return v
    if type(v) in (list, tuple): return [enc(x) for x in v]
    if type(v) is dict: return {"__dict__": {str(k): enc(x) for k, x in v.items()}}
    nid[0] += 1
    objs[nid[0]] = v
    return {"__pyref__": nid[0], "type": type(v).__name__}
def dec(v):
    if isinstance(v, list): return [dec(x) for x in v]
    if isinstance(v, dict):
        if "__pyref__" in v: return objs[v["__pyref__"]]
        if "__dict__" in v: return {k: dec(x) for k, x in v["__dict__"].items()}
    return v
out = sys.__stdout__
sys.stdout = sys.stderr
for line in sys.stdin:
    try:
        m = json.loads(line)
        op = m["op"]
        if op == "import":
            r = importlib.import_module(m["name"])
        elif op == "getattr":
            r = getattr(dec(m["ref"]), m["name"])
        elif op == "setattr":
            setattr(dec(m["ref"]), m["name"], dec(m["value"])); r = None
        elif op == "call":
            f = dec(m["ref"])
            if m.get("name"): f = getattr(f, m["name"])
            r = f(*dec(m["args"]), **dec(m.get("kwargs", {})))
        elif op == "getitem":
            r = dec(m["ref"])[dec(m["key"])]
        elif op == "setitem":
            dec(m["ref"])[dec(m["key"])] = dec(m["value"]); r = None
        elif op == "list":
            r = list(dec(m["ref"]))
        elif op == "len":
            r = len(dec(m["ref"]))
        elif op == "repr":
            o = dec(m["ref"]); r = str(o)
        elif op == "eval":
            r = eval(m["code"], ns)
        elif op == "set":
            ns[m["name"]] = dec(m["value"]); r = None
        elif op == "exec":
            exec(m["code"], ns); r = None
        elif op == "free":
            objs.pop(m["id"], None); r = None
        else:
            raise ValueError("unknown op " + op)
        out.write(json.dumps({"ok": enc(r)}) + "\n")
    except BaseException as e:
        out.write(json.dumps({"error": type(e).__name__ + ": " + str(e), "missing": isinstance(e, ModuleNotFoundError), "trace": traceback.format_exc()}) + "\n")
    out.flush()
)PY";

static std::string home(){const char* h=std::getenv("HOME");return h?h:".";}
static std::string venv(){const char* e=std::getenv("ZL_PYTHON_ENV");return e?e:home()+"/.zl/python";}
static std::string python(){
 const char* e=std::getenv("ZL_PYTHON");if(e)return e;
 auto v=venv()+"/bin/python3";if(access(v.c_str(),X_OK)==0)return v;return "python3";}
// make ~/.zl/python (sees the system packages too) and install a package into it
static bool pip_install(const std::string& pkg){
 auto v=venv();std::fflush(stdout);
 if(access((v+"/bin/python3").c_str(),X_OK)!=0){std::cerr<<"[zl] creating Python environment "<<v<<"\n";if(system(("python3 -m venv --system-site-packages "+quote(v)).c_str())!=0){std::cerr<<"[zl] python3 -m venv failed (is Python 3 installed?)\n";return false;}}
 std::cerr<<"[zl] installing Python package "<<pkg<<"...\n";
 return system((quote(v+"/bin/python3")+" -m pip install --quiet "+quote(pkg)).c_str())==0;}

static void start(){
 if(to_py)return;
 int in[2],out[2];if(pipe(in)||pipe(out))fail("python: cannot make pipes");
 std::fflush(stdout);
 py_pid=fork();if(py_pid<0)fail("python: cannot start");
 if(py_pid==0){dup2(in[0],0);dup2(out[1],1);close(in[1]);close(out[0]);auto p=python();execlp(p.c_str(),p.c_str(),"-u","-c",bridge,(char*)nullptr);_exit(127);}
 close(in[0]);close(out[1]);to_py=fdopen(in[1],"w");from_py=fdopen(out[0],"r");}

// ---- tiny JSON ----
static void jstr(std::string& o,const std::string& s){o+='"';for(unsigned char c:s){if(c=='"'||c=='\\'){o+='\\';o+=c;}else if(c=='\n')o+="\\n";else if(c=='\r')o+="\\r";else if(c=='\t')o+="\\t";else if(c<32){char b[8];std::snprintf(b,8,"\\u%04x",c);o+=b;}else o+=c;}o+='"';}
static void enc(std::string& o,V* v){
 if(!v||v->k==V::Nil){o+="null";return;}
 if(v->k==V::Int){o+=std::to_string(v->i);return;}
 if(v->k==V::Real){char b[40];std::snprintf(b,40,"%.17g",v->d);o+=b;return;}
 if(v->k==V::Text){jstr(o,v->s);return;}
 if(v->k==V::List){o+='[';for(size_t i=0;i<v->a.size();i++){if(i)o+=',';enc(o,v->a[i]);}o+=']';return;}
 if(v->k==V::Arr){auto p=(long long*)v->i;o+='[';for(long long i=0;i<p[0];i++){if(i)o+=',';if(p[1]==1){double d;std::memcpy(&d,&p[2+i],8);char b[40];std::snprintf(b,40,"%.17g",d);o+=b;}else o+=std::to_string(p[2+i]);}o+=']';return;}
 if(v->k==V::Obj&&v->fields.count("__pyid")){o+="{\"__pyref__\":"+std::to_string(v->fields["__pyid"]->i)+"}";return;}
 if(v->k==V::Obj){o+="{\"__dict__\":{";bool first=true;for(auto& f:v->fields){if(f.first.rfind("__",0)==0)continue;if(!first)o+=',';first=false;jstr(o,f.first);o+=':';enc(o,f.second);}o+="}}";return;}
 o+="null";}
struct J{const std::string& s;size_t p=0;
 void ws(){while(p<s.size()&&isspace((unsigned char)s[p]))p++;}
 std::string str(){std::string r;p++;while(p<s.size()&&s[p]!='"'){char c=s[p++];if(c!='\\'){r+=c;continue;}char e=s[p++];
   if(e=='n')r+='\n';else if(e=='t')r+='\t';else if(e=='r')r+='\r';else if(e=='b')r+='\b';else if(e=='f')r+='\f';
   else if(e=='u'){unsigned u=std::stoul(s.substr(p,4),nullptr,16);p+=4;if(u>=0xD800&&u<0xDC00&&s.compare(p,2,"\\u")==0){unsigned l=std::stoul(s.substr(p+2,4),nullptr,16);p+=6;u=0x10000+((u-0xD800)<<10)+(l-0xDC00);}
    if(u<0x80)r+=(char)u;else if(u<0x800){r+=(char)(0xC0|(u>>6));r+=(char)(0x80|(u&63));}else if(u<0x10000){r+=(char)(0xE0|(u>>12));r+=(char)(0x80|((u>>6)&63));r+=(char)(0x80|(u&63));}else{r+=(char)(0xF0|(u>>18));r+=(char)(0x80|((u>>12)&63));r+=(char)(0x80|((u>>6)&63));r+=(char)(0x80|(u&63));}}
   else r+=e;}p++;return r;}
 V* val(){ws();if(p>=s.size())return z5_nil();char c=s[p];
  if(c=='"')return text(str());
  if(c=='['){p++;auto l=make(V::List);ws();if(s[p]==']'){p++;return l;}while(true){l->a.push_back(val());ws();if(s[p]==','){p++;continue;}p++;break;}return l;}
  if(c=='{'){p++;std::map<std::string,z5::Ref> m;ws();if(s[p]!='}')while(true){ws();auto k=str();ws();p++;m[k]=val();ws();if(s[p]==','){p++;continue;}break;}p++;
   if(m.count("__pyref__")){auto o=make(V::Obj);o->s="PyObject";o->fields["__pyid"]=m["__pyref__"];o->fields["__pytype"]=m.count("type")?(V*)m["type"]:text("object");return o;}
   if(m.count("__dict__")){auto o=make(V::Obj);o->s="dict";auto d=m["__dict__"];if(d->k==V::Obj)o->fields=d->fields;return o;}
   auto o=make(V::Obj);o->s="dict";o->fields=m;return o;}
  if(s.compare(p,4,"null")==0){p+=4;return z5_nil();}
  if(s.compare(p,4,"true")==0){p+=4;return integer(1);}
  if(s.compare(p,5,"false")==0){p+=5;return integer(0);}
  size_t e=p;bool fl=false;while(e<s.size()&&(isdigit((unsigned char)s[e])||s[e]=='-'||s[e]=='+'||s[e]=='.'||s[e]=='e'||s[e]=='E')){if(s[e]=='.'||s[e]=='e'||s[e]=='E')fl=true;e++;}
  auto num=s.substr(p,e-p);p=e;if(fl)return real(std::stod(num));try{return integer(std::stoll(num));}catch(...){return real(std::stod(num));}}};

static V* request(const std::string& msg){
 start();fputs(msg.c_str(),to_py);fputc('\n',to_py);fflush(to_py);
 std::string line;char b[65536];
 while(fgets(b,sizeof b,from_py)){line+=b;if(!line.empty()&&line.back()=='\n')break;}
 if(line.empty())fail("python stopped (is Python 3 installed? try: python3 --version)");
 J j{line};auto r=j.val();
 if(r->fields.count("ok"))return r->fields["ok"];
 auto err=r->fields.count("error")?show(r->fields["error"]):std::string("unknown error");
 bool missing=r->fields.count("missing")&&z5_truth(r->fields["missing"]);
 if(missing){V* m=make(V::Obj);m->s="__missing";m->fields["error"]=text(err);return m;}
 fail("python: "+err);}

static std::string ref(V* o){return "{\"__pyref__\":"+std::to_string(o->fields.at("__pyid")->i)+"}";}
static bool is_kw(V* v){return v&&v->k==V::Obj&&v->s=="__kw";}
static std::string kwargs_json(z5::VL& a){std::string o="{\"__dict__\":{";bool first=true;for(auto v:a)if(is_kw(v)){if(!first)o+=',';first=false;jstr(o,v->fields["name"]->s);o+=':';enc(o,v->fields["value"]);}return o+"}}";}
static std::string args_json(z5::VL& a,size_t from){std::string o="[";bool first=true;for(size_t i=from;i<a.size();i++){if(is_kw(a[i]))continue;if(!first)o+=',';first=false;enc(o,a[i]);}return o+"]";}

// py.import("numpy") -> module handle; installs it into ~/.zl/python when it is missing
static V* import(const std::string& name,const std::string& alias){
 std::string msg="{\"op\":\"import\",\"name\":";jstr(msg,name);msg+="}";
 V* r=request(msg);
 if(r->k==V::Obj&&r->s=="__missing"){
  auto top=name.substr(0,name.find('.'));
  if(!pip_install(top))fail("python: module "+name+" is missing and could not be installed (try: zl install py:"+top+")");
  // restart the helper so it sees the new package
  if(to_py){fclose(to_py);fclose(from_py);to_py=from_py=nullptr;waitpid(py_pid,nullptr,0);}
  r=request(msg);
  if(r->k==V::Obj&&r->s=="__missing")fail("python: "+show(r->fields["error"])+" (the package name may differ from the module name: zl install py:<package>)");}
 globals[alias.empty()?name.substr(name.rfind('.')+1):alias]=r;
 return r;}

V* method(V* o,const std::string& name,z5::VL& a){
 std::string msg="{\"op\":\"call\",\"ref\":"+ref(o)+",\"name\":";jstr(msg,name);msg+=",\"args\":"+args_json(a,0)+",\"kwargs\":"+kwargs_json(a)+"}";return request(msg);}
V* field(V* o,const std::string& name){std::string msg="{\"op\":\"getattr\",\"ref\":"+ref(o)+",\"name\":";jstr(msg,name);msg+="}";return request(msg);}
void setfield(V* o,const std::string& name,V* v){std::string msg="{\"op\":\"setattr\",\"ref\":"+ref(o)+",\"name\":";jstr(msg,name);msg+=",\"value\":";enc(msg,v);msg+="}";request(msg);}
V* index(V* o,V* k){std::string msg="{\"op\":\"getitem\",\"ref\":"+ref(o)+",\"key\":";enc(msg,k);msg+="}";return request(msg);}
void setindex(V* o,V* k,V* v){std::string msg="{\"op\":\"setitem\",\"ref\":"+ref(o)+",\"key\":";enc(msg,k);msg+=",\"value\":";enc(msg,v);msg+="}";request(msg);}
V* tolist(V* o){return request("{\"op\":\"list\",\"ref\":"+ref(o)+"}");}
long long length(V* o){auto r=request("{\"op\":\"len\",\"ref\":"+ref(o)+"}");return r->k==V::Int?r->i:0;}
std::string repr(V* o){auto r=request("{\"op\":\"repr\",\"ref\":"+ref(o)+"}");return r->k==V::Text?r->s:show(r);}

// plain JSON (for the url library): objects become {"key": value}
void plain_json(std::string& o,V* v){
 if(v&&v->k==V::List){o+='[';for(size_t i=0;i<v->a.size();i++){if(i)o+=',';plain_json(o,v->a[i]);}o+=']';return;}
 if(v&&v->k==V::Obj&&!v->fields.count("__pyid")){o+='{';bool first=true;for(auto& f:v->fields){if(f.first.rfind("__",0)==0)continue;if(!first)o+=',';first=false;jstr(o,f.first);o+=':';plain_json(o,f.second);}o+='}';return;}
 enc(o,v);}
V* json_parse(const std::string& t){J j{t};return j.val();}
// py.import / py.eval / py.exec / py.install, and calls on Python objects
V* ns_method(const std::string& m,z5::VL& a){
 py_repr=repr;
 if(m=="import"){if(a.empty())fail("py.import(\"module\")");return import(show(a[0]),a.size()>1?show(a[1]):"");}
 if(m=="eval"){std::string msg="{\"op\":\"eval\",\"code\":";jstr(msg,show(a.at(0)));msg+="}";return request(msg);}
 if(m=="exec"){std::string msg="{\"op\":\"exec\",\"code\":";jstr(msg,show(a.at(0)));msg+="}";return request(msg);}
 if(m=="install"){return z5_bool(pip_install(show(a.at(0))));}
 if(m=="set"){if(a.size()!=2)fail("py.set(\"name\", value)");std::string msg="{\"op\":\"set\",\"name\":";jstr(msg,show(a[0]));msg+=",\"value\":";enc(msg,a[1]);msg+="}";request(msg);return z5_nil();}
 if(m=="get"){std::string msg="{\"op\":\"eval\",\"code\":";jstr(msg,show(a.at(0)));msg+="}";return request(msg);}
 fail("py."+m+" does not exist. Available: import, eval, exec, set, get, install");}
}
// imports written as #import { py:name } run before the program
extern "C" void z5_py_import(const char* name,const char* alias){z5::py_repr=zpy::repr;zpy::import(name,alias);}

// name=value arguments (used by Python calls)
extern "C" Z5V* z5_kwarg(const char* name,Z5V* v){auto o=z5::make(Z5V::Obj);o->s="__kw";o->fields["name"]=z5::text(name);o->fields["value"]=v;return o;}
static void no_kwargs(z5::VL& a,const std::string& who){for(auto v:a)if(v&&v->k==Z5V::Obj&&v->s=="__kw")z5::fail("named arguments (name=value) work with Python functions; "+who+"() takes them in order");}
// calling a value, e.g. module.make_class(...)(1, 2): works for Python objects
extern "C" Z5V* z5_callvalue(Z5V* f,Z5V* args){if(is_py(f))return zpy::method(f,"",args->a);if(f&&f->k==Z5V::Obj&&f->s=="__fn")return z5::invoke(z5::show(f->fields["name"]),z5_nil(),args);if(f&&f->k==Z5V::Text&&z5::funcs.count(f->s))return z5::invoke(f->s,z5_nil(),args);z5::fail("this value cannot be called like a function ("+z5::type_name(f)+")");}
extern "C" Z5V* z5_call(const char*,Z5V*);
extern "C" Z5V* z5_callname(Z5E* e,const char* n,Z5V* args){std::string s=n;if(e&&e->count(s)){auto v=e->at(s);if(v&&((v->k==Z5V::Obj&&v->s=="__fn")||is_py(v)))return z5_callvalue(v,args);}return z5_call(n,args);}
// ---------------------------------------------------------------------
// zcodec: native, multi-core zp3 / zp4 codec (same file format as the ZL
// version in media_codec.zl, so old files still open; bit-exact output).
// ---------------------------------------------------------------------
namespace zcodec {
using namespace z5;
typedef unsigned char u8; typedef unsigned long long u64; typedef long long i64;
static int cores(){unsigned c=std::thread::hardware_concurrency();return c<2?2:(int)c;}
struct BW{std::vector<u8>& o;u64 b=0;int n=0;explicit BW(std::vector<u8>& v):o(v){}
 void put(u64 v,int nb){if(!nb)return;b=(b<<nb)|v;n+=nb;while(n>=8){n-=8;o.push_back((u8)(b>>n));b&=n?((1ULL<<n)-1):0;}}
 void flush(){if(n>0)put(0,8-n);}};
static inline i64 zig(i64 r){return r>0?2*r-1:-2*r;}
static inline i64 unzig(i64 u){return (u&1)?(u+1)/2:-(u/2);}
static inline void rice(BW& w,u64 u,int k){u64 q=u>>k;if(q<24){w.put(((1ULL<<q)-1)*2,(int)q+1);if(k>0)w.put(u&((1ULL<<k)-1),k);}else{w.put((1ULL<<24)-1,24);w.put(u>>16,24);w.put(u&0xFFFF,16);}}
static inline void gamma(BW& w,u64 n){int L=0;while(L<40&&(1ULL<<(L+1))<=n)L++;if(L>0)w.put(0,L);w.put(n,L+1);}
// one zp4 frame: residuals are made 4096 at a time while coding (same bytes as before)
static void encode_frame(const u8* f,const u8* p,bool key,size_t n,std::vector<u8>& o){BW w(o);int16_t res[4096];
 for(size_t b=0;b<n;b+=4096){size_t e=std::min(n,b+4096);i64 total=0;
  if(key){for(size_t i=b;i<e;i++){res[i-b]=(int16_t)(f[i]-(i>=3?f[i-3]:0));total+=zig(res[i-b]);}}else{for(size_t i=b;i<e;i++){res[i-b]=(int16_t)(f[i]-p[i]);total+=zig(res[i-b]);}}
  i64 mean=total/(i64)(e-b);int k=0;while(k<24&&(i64)(1ULL<<(k+1))<=mean)k++;w.put(k,5);
  size_t m=e-b,i=0;while(i<m){if(res[i]==0){u64 run=0;while(i<m&&res[i]==0){run++;i++;}rice(w,0,k);gamma(w,run);}else{rice(w,(u64)zig(res[i]),k);i++;}}}
 w.flush();}
template<class T> static void encode(const T* res,size_t n,std::vector<u8>& o){BW w(o);
 for(size_t b=0;b<n;b+=4096){size_t e=std::min(n,b+4096);i64 total=0;for(size_t i=b;i<e;i++)total+=zig(res[i]);i64 mean=total/(i64)(e-b);int k=0;while(k<24&&(i64)(1ULL<<(k+1))<=mean)k++;w.put(k,5);
  size_t i=b;while(i<e){if(res[i]==0){u64 run=0;while(i<e&&res[i]==0){run++;i++;}rice(w,0,k);gamma(w,run);}else{rice(w,(u64)zig(res[i]),k);i++;}}}
 w.flush();}
struct BR{const u8* d;size_t len,p;u64 b=0;int n=0;
 inline void fill(){while(n<=48&&p<len){b=(b<<8)|d[p++];n+=8;}}
 inline u64 get(int nb){if(!nb)return 0;if(n<nb)fill();if(n<nb)return 0;n-=nb;u64 v=b>>n;b&=n?((1ULL<<n)-1):0;return v;}
 inline u64 unrice(int k){int q=0;while(q<24&&get(1)==1)q++;if(q==24){u64 hi=get(24);return hi*65536+get(16);}return ((u64)q<<k)+get(k);}
 inline u64 ungamma(){int L=0;while(L<40&&get(1)==0)L++;return (1ULL<<L)+get(L);}};
template<class T> static size_t decode(const u8* d,size_t len,size_t at,T* res,size_t n){BR r{d,len,at};
 for(size_t b=0;b<n;b+=4096){size_t e=std::min(n,b+4096);int k=(int)r.get(5);size_t i=b;
  while(i<e){u64 u=r.unrice(k);if(u==0){u64 run=r.ungamma();size_t stop=(run>e-i)?e:i+(size_t)run;while(i<stop)res[i++]=0;}else res[i++]=(T)unzig((i64)u);}}
 return r.p-r.n/8;}
static void put32(std::vector<u8>& o,u64 v){o.push_back(v&255);o.push_back((v>>8)&255);o.push_back((v>>16)&255);o.push_back((v>>24)&255);}
static u64 get32(const u8* d,size_t at){return (u64)d[at]|((u64)d[at+1]<<8)|((u64)d[at+2]<<16)|((u64)d[at+3]<<24);}
static inline i64 half(i64 v){i64 m=v%2;if(m<0)m+=2;return (v-m)/2;}
static inline i64 pred(const int* x,i64 i,int o){if(o==0||i<1)return 0;if(o==1||i<2)return x[i-1];if(o==2||i<3)return 2LL*x[i-1]-x[i-2];return 3LL*x[i-1]-3LL*x[i-2]+x[i-3];}
// progress bar: [media] label  [#####---------------]  25%  250/1000 frames  EST: 0:42  120.0 frames/s
static std::string clk(i64 s){char b[32];if(s>=3600)snprintf(b,32,"%lld:%02lld:%02lld",s/3600,s/60%60,s%60);else snprintf(b,32,"%lld:%02lld",s/60,s%60);return b;}
static int term_cols(){struct winsize w;if(ioctl(STDOUT_FILENO,TIOCGWINSZ,&w)==0&&w.ws_col>20)return w.ws_col;const char* c=getenv("COLUMNS");int v=c?atoi(c):0;return v>20?v:80;}
// one line that is rewritten in place (cut to the terminal width so it never wraps)
static void status_line(const std::string& l){std::string t=l;int w=term_cols()-1;if((int)t.size()>w)t.resize(w);std::printf("\r%s\033[K",t.c_str());std::fflush(stdout);}
struct Bar{std::string label;i64 total;std::chrono::steady_clock::time_point t0=std::chrono::steady_clock::now(),last;bool on;
 Bar(const std::string& l,i64 t):label(l),total(t),on(!l.empty()){last=t0-std::chrono::seconds(1);}
 void show(i64 done,bool force=false){if(!on)return;auto now=std::chrono::steady_clock::now();if(!force&&now-last<std::chrono::milliseconds(250))return;last=now;double sp=std::chrono::duration<double>(now-t0).count();double v=sp>0?done/sp:0;char b[256];
  if(total>0){int pct=(int)std::min<i64>(100,done*100/total);std::string bar;for(int i=0;i<20;i++)bar+=i<pct/5?'#':'-';
   snprintf(b,256,"[media] %s [%s] %3d%% %lld/%lld EST: %s %.0f fps",label.c_str(),bar.c_str(),pct,done,total,clk(v>0&&total>done?(i64)((total-done)/v):0).c_str(),v);}
  else snprintf(b,256,"[media] %s %lld frames %.0f fps",label.c_str(),done,v);status_line(b);}
 void end(i64 done){if(!on)return;if(total<done)total=done;show(done,true);std::printf("\n");std::fflush(stdout);}};
// ---- zp3 ----
static std::vector<u8> zp3_encode(const std::vector<int16_t>& pcm,i64 frames,int ch,int rate){
 std::vector<u8> o={90,80,51,48,1,(u8)ch};put32(o,rate);put32(o,frames);
 std::vector<int> x((size_t)(frames*ch));
 for(i64 f=0;f<frames;f++){if(ch==2){i64 l=pcm[2*f],r=pcm[2*f+1];x[f]=(int)half(l+r);x[frames+f]=(int)(l-r);}else for(int c=0;c<ch;c++)x[c*frames+f]=pcm[f*ch+c];}
 i64 blocks=(frames+4095)/4096;std::vector<std::vector<u8>> parts((size_t)(blocks*ch));
 auto work=[&](i64 from,i64 to){std::vector<int> res(4096);for(i64 j=from;j<to;j++){i64 b=(j/ch)*4096;int c=(int)(j%ch);i64 n=std::min<i64>(4096,frames-b);i64 st=c*frames+b;
   int best=0;i64 bs=-1;for(int od=0;od<=3;od++){i64 s=0;for(i64 i=st;i<st+n;i++)s+=std::llabs(x[i]-pred(x.data(),i,od));if(bs<0||s<bs){bs=s;best=od;}}
   for(i64 i=0;i<n;i++)res[i]=(int)(x[st+i]-pred(x.data(),st+i,best));auto& p=parts[j];p.push_back((u8)best);encode(res.data(),(size_t)n,p);}};
 i64 total=blocks*ch;int T=cores();std::vector<std::thread> th;for(int t=0;t<T;t++){i64 a=total*t/T,b=total*(t+1)/T;th.emplace_back(work,a,b);}for(auto& t:th)t.join();
 for(auto& p:parts)o.insert(o.end(),p.begin(),p.end());return o;}
// decodes all channels correctly (each channel fully, in order), writes s16le interleaved
static i64 zp3_decode(const u8* d,size_t len,size_t s,FILE* out){
 if(s+14>len)return 0;int ch=d[s+5];i64 frames=(i64)get32(d,s+10);if(ch<1||frames<=0)return 0;
 std::vector<int> x((size_t)(frames*ch));std::vector<size_t> pos;std::vector<int> ord;size_t at=s+14;std::vector<int> res(4096);
 // find where every block starts (decoding is needed to know where each ends)
 for(i64 b=0;b<frames;b+=4096){i64 n=std::min<i64>(4096,frames-b);for(int c=0;c<ch;c++){if(at>=len)break;pos.push_back(at+1);ord.push_back(d[at]);at=decode(d,len,at+1,res.data(),(size_t)n);}}
 // channel by channel, so every prediction sees the right earlier values
 for(int c=0;c<ch;c++){for(i64 bi=0,b=0;b<frames;b+=4096,bi++){size_t j=(size_t)(bi*ch+c);if(j>=pos.size())break;i64 n=std::min<i64>(4096,frames-b);decode(d,len,pos[j],res.data(),(size_t)n);i64 st=c*frames+b;
   for(i64 i=0;i<n;i++)x[st+i]=(int)(res[i]+pred(x.data(),st+i,ord[j]));}}
 std::vector<int16_t> buf;buf.reserve(1<<16);
 for(i64 f=0;f<frames;f++){if(ch==2){i64 side=x[frames+f];i64 mid=(i64)x[f]*2+std::llabs(side%2);i64 l=half(mid+side);buf.push_back((int16_t)l);buf.push_back((int16_t)(l-side));}else for(int c=0;c<ch;c++)buf.push_back((int16_t)x[c*frames+f]);
  if(buf.size()>=(1<<16)-8){fwrite(buf.data(),2,buf.size(),out);buf.clear();}}
 fwrite(buf.data(),2,buf.size(),out);return frames;}
// ---- mapped files ----
struct Map{const u8* d=nullptr;size_t len=0;int fd=-1;
 bool open(const std::string& p){fd=::open(p.c_str(),O_RDONLY);if(fd<0)return false;struct stat st;if(fstat(fd,&st)){::close(fd);fd=-1;return false;}len=(size_t)st.st_size;if(!len)return true;void* m=mmap(nullptr,len,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){::close(fd);fd=-1;return false;}d=(const u8*)m;return true;}
 ~Map(){if(d)munmap((void*)d,len);if(fd>=0)::close(fd);}};
// ---- zp4 reader: decodes frames ahead on every core ----
struct Zp4{Map m;int W=0,H=0,fps=30;size_t n=0;std::vector<size_t> off;std::vector<char> key;i64 audio=-1;size_t cur=0,qnext=0;std::vector<u8> frame;std::deque<std::future<std::vector<int16_t>>> q;
 bool open(const std::string& p){if(!m.open(p)||m.len<14||m.d[0]!=90||m.d[1]!=80||m.d[2]!=52||m.d[3]!=48)return false;W=m.d[4]+m.d[5]*256;H=m.d[6]+m.d[7]*256;fps=m.d[8]?m.d[8]:30;n=(size_t)W*H*3;
  size_t at=9;while(at+5<=m.len&&m.d[at]!=69){if(m.d[at]==70){if(at+6>m.len)break;off.push_back(at);key.push_back(m.d[at+1]==1);at+=6+get32(m.d,at+2);}else{audio=(i64)at+5;at+=5+get32(m.d,at+1);}}
  frame.assign(n,0);return true;}
 void refill(){size_t ahead=(size_t)cores()+2;while(q.size()<ahead&&qnext<off.size()){size_t i=qnext++;q.push_back(std::async(std::launch::async,[this,i]{std::vector<int16_t> r(n);decode(m.d,m.len,off[i]+6,r.data(),n);return r;}));}}
 void drop(){for(auto& f:q)f.wait();q.clear();}
 bool next(){if(cur>=off.size())return false;refill();auto r=q.front().get();q.pop_front();refill();u8* fr=frame.data();
  if(key[cur]){for(size_t i=0;i<n;i++)fr[i]=(u8)(r[i]+(i>=3?fr[i-3]:0));}else{for(size_t i=0;i<n;i++)fr[i]=(u8)(fr[i]+r[i]);}cur++;return true;}
 void seek(size_t t){if(t>off.size())t=off.size();size_t k=t;while(k>0&&!key[k])k--;drop();cur=k;qnext=k;std::fill(frame.begin(),frame.end(),0);while(cur<t&&next()){}}
 ~Zp4(){drop();}};
static std::map<i64,std::unique_ptr<Zp4>> open_files;static i64 next_id=1;
static Zp4& get(V* v){auto i=open_files.find(asint(v));if(i==open_files.end())fail("zp4: file is closed");return *i->second;}
static std::string q(const std::string& s){std::string r="'";for(char c:s){if(c=='\'')r+="'\\''";else r+=c;}return r+"'";}
V* call(const std::string& s,z5::VL& a){
 if(s.rfind("__zp",0)!=0)return nullptr;
 if(s=="__zp4_open"){auto z=std::make_unique<Zp4>();if(!z->open(show(a.at(0))))return integer(-1);auto id=next_id++;open_files[id]=std::move(z);return integer(id);}
 if(s=="__zp4_info"){auto& z=get(a.at(0));auto l=make(V::List);l->a={integer(z.W),integer(z.H),integer(z.fps),integer((i64)z.off.size()),integer(z.audio)};return l;}
 if(s=="__zp4_read"){auto& z=get(a.at(0));auto& b=zg::buf(a.at(1)).bytes;if(b.size()<(size_t)z.W*z.H*4)fail("zp4: buffer is too small");if(!z.next())return integer(0);const u8* f=z.frame.data();size_t px=(size_t)z.W*z.H;u8* o=b.data();for(size_t j=0;j<px;j++){o[4*j]=f[3*j];o[4*j+1]=f[3*j+1];o[4*j+2]=f[3*j+2];o[4*j+3]=255;}return integer((i64)px*4);}
 if(s=="__zp4_seek"){get(a.at(0)).seek((size_t)std::max<i64>(0,asint(a.at(1))));return z5_nil();}
 if(s=="__zp4_close"){open_files.erase(asint(a.at(0)));return z5_nil();}
 // frames -> a command's stdin as raw rgb24 (ffmpeg / mpv); returns frames written
 if(s=="__zp4_pipe"){Zp4 z;if(!z.open(show(a.at(0))))fail("zp4: not a zp4 file: "+show(a.at(0)));std::signal(SIGPIPE,SIG_IGN);std::fflush(stdout);FILE* p=popen(show(a.at(1)).c_str(),"w");if(!p)fail("zp4: cannot start: "+show(a.at(1)));
  Bar bar(a.size()>2?show(a[2]):"",(i64)z.off.size());i64 c=0;while(z.next()){if(fwrite(z.frame.data(),1,z.n,p)!=z.n)break;c++;bar.show(c);}bar.end(c);pclose(p);return integer(c);}
 // sound of a zp4 (or a zp3 file, offset 0) -> raw s16le file; returns sample frames
 if(s=="__zp3_decode"){Map m;if(!m.open(show(a.at(0))))fail("zp3: cannot open "+show(a.at(0)));i64 at=asint(a.at(1));if(at<0){Zp4 z;if(!z.open(show(a.at(0))))return integer(0);at=z.audio;if(at<0)return integer(0);}
  if(m.len<(size_t)at+14||m.d[at]!=90||m.d[at+1]!=80||m.d[at+2]!=51)return integer(0);FILE* o=std::fopen(show(a.at(2)).c_str(),"wb");if(!o)fail("zp3: cannot write "+show(a.at(2)));i64 fr=zp3_decode(m.d,m.len,(size_t)at,o);std::fclose(o);return integer(fr);}
 // raw s16le stereo 44.1k file -> zp3 ("file") or an 'A' chunk appended to a zp4 ("chunk")
 if(s=="__zp3_encode"){Map m;if(!m.open(show(a.at(0))))fail("zp3: cannot open "+show(a.at(0)));size_t ns=m.len/2;std::vector<int16_t> pcm(ns);if(ns)std::memcpy(pcm.data(),m.d,ns*2);i64 frames=(i64)(ns/2);
  auto bytes=zp3_encode(pcm,frames,2,44100);bool chunk=a.size()>2&&show(a[2])=="chunk";FILE* o=std::fopen(show(a.at(1)).c_str(),chunk?"ab":"wb");if(!o)fail("zp3: cannot write "+show(a.at(1)));
  if(chunk){std::vector<u8> h={65};put32(h,bytes.size());fwrite(h.data(),1,h.size(),o);}fwrite(bytes.data(),1,bytes.size(),o);std::fclose(o);return integer((i64)bytes.size());}
 // video frames from a command (rgb24) -> zp4 frames, coded on every core; returns frames
 if(s=="__zp4_encode"){std::string cmd=show(a.at(0)),out=show(a.at(1));int W=(int)asint(a.at(2)),H=(int)asint(a.at(3)),fps=(int)asint(a.at(4));i64 total=a.size()>5?asint(a[5]):0;Bar bar(a.size()>6?show(a[6]):"",total);
  std::fflush(stdout);FILE* in=popen(cmd.c_str(),"r");if(!in)fail("zp4: cannot start: "+cmd);FILE* o=std::fopen(out.c_str(),"wb");if(!o){pclose(in);fail("media: cannot write "+out);}
  u8 head[9]={90,80,52,48,(u8)(W%256),(u8)(W/256),(u8)(H%256),(u8)(H/256),(u8)fps};fwrite(head,1,9,o);size_t n=(size_t)W*H*3;int K=cores();
  // two sets of frames: one is read from ffmpeg while the other is coded on every core
  std::vector<std::vector<u8>> fr[2]={std::vector<std::vector<u8>>(K,std::vector<u8>(n)),std::vector<std::vector<u8>>(K,std::vector<u8>(n))};std::vector<std::vector<u8>> outs(K);std::vector<u8> prev(n,0);i64 count=0;
  auto read_set=[&](int set){int got=0;while(got<K){size_t r=0;while(r<n){size_t x=fread(fr[set][got].data()+r,1,n-r,in);if(!x)break;r+=x;}if(r<n)break;got++;}return got;};
  int cur=0;int got=read_set(0);
  while(got>0){auto next=std::async(std::launch::async,read_set,1-cur);auto& F=fr[cur];
   std::vector<std::thread> th;for(int j=0;j<got;j++)th.emplace_back([&,j]{outs[j].clear();encode_frame(F[j].data(),j==0?prev.data():F[j-1].data(),(count+j)%60==0,n,outs[j]);});
   for(auto& t:th)t.join();
   for(int j=0;j<got;j++){std::vector<u8> h={70,(u8)((count+j)%60==0?1:0)};put32(h,outs[j].size());fwrite(h.data(),1,h.size(),o);fwrite(outs[j].data(),1,outs[j].size(),o);}
   std::memcpy(prev.data(),F[got-1].data(),n);count+=got;bar.show(count);int was=got;got=next.get();cur=1-cur;if(was<K)break;}
  bar.end(count);pclose(in);std::fclose(o);return integer(count);}
 return nullptr;}
}

// ---------------------------------------------------------------------
// zkeys: keyboard in the terminal (no Enter needed)
//   key()              the key pressed since the last call, "" if none
//   waitkey()          waits for a key and gives its name
//   keypressed("a") { } / listen { }   (blocks, see imports.hpp)
// names: "a" "B" "1" "space" "enter" "esc" "tab" "backspace" "up" "down" "left" "right"
// ---------------------------------------------------------------------
#include <termios.h>
namespace zkeys {
static bool raw=false;static struct termios old;static std::string cur;static std::set<std::string> checked;static bool first=true;
static void restore(){if(raw){tcsetattr(STDIN_FILENO,TCSANOW,&old);raw=false;}}
static void make_raw(){if(raw||!isatty(STDIN_FILENO))return;tcgetattr(STDIN_FILENO,&old);struct termios t=old;t.c_lflag&=~(ICANON|ECHO);t.c_cc[VMIN]=0;t.c_cc[VTIME]=0;tcsetattr(STDIN_FILENO,TCSANOW,&t);raw=true;static bool once=false;if(!once){once=true;std::atexit(restore);}}
static int byte_within(int ms){fd_set f;FD_ZERO(&f);FD_SET(STDIN_FILENO,&f);struct timeval tv{0,ms*1000};if(select(STDIN_FILENO+1,&f,nullptr,nullptr,&tv)<=0)return -1;unsigned char c;return read(STDIN_FILENO,&c,1)==1?c:-1;}
static std::string read_key(int wait_ms){make_raw();int c=byte_within(wait_ms);if(c<0)return "";
 if(c==27){int c2=byte_within(5);if(c2<0)return "esc";if(c2=='['||c2=='O'){int c3=byte_within(5);switch(c3){case 'A':return "up";case 'B':return "down";case 'C':return "right";case 'D':return "left";case 'H':return "home";case 'F':return "end";}
   while(c3>=0&&!(c3>='@'&&c3<='~'))c3=byte_within(5);return "";}return "esc";}
 if(c==' ')return "space";if(c=='\n'||c=='\r')return "enter";if(c=='\t')return "tab";if(c==127||c==8)return "backspace";
 if(c>=0x80){std::string u(1,(char)c);int more=(c>=0xF0)?3:(c>=0xE0)?2:1;for(int i=0;i<more;i++){int x=byte_within(5);if(x<0)break;u+=(char)x;}return u;}
 return std::string(1,(char)c);}
static bool same(const std::string& want,const std::string& got){if(got.empty())return false;if(want=="any")return true;return want==got;}
}
// ---------------------------------------------------------------------
// zui: CustomTkinter-like widgets for zgraphics (drawn by the runtime, crisp on Retina)
// ---------------------------------------------------------------------
namespace zui {
using namespace z5;
struct Col{double r,g,b,a;};
static Col col(const std::string& h0,Col def){std::string h=h0;if(h.empty())return def;static std::map<std::string,std::string> names={{"white","#ffffff"},{"black","#000000"},{"red","#e74c3c"},{"green","#2fa572"},{"blue","#1f6aa5"},{"yellow","#f1c40f"},{"orange","#e67e22"},{"purple","#8e44ad"},{"gray","#808080"},{"grey","#808080"},{"transparent","#00000000"}};
 auto it=names.find(h);if(it!=names.end())h=it->second;if(h[0]=='#')h=h.substr(1);if(h.size()!=6&&h.size()!=8)return def;auto x=[&](int i){return std::stoi(h.substr(i,2),nullptr,16)/255.0;};return {x(0),x(2),x(4),h.size()==8?x(6):1.0};}
struct Theme{Col bg,frame,frame2,text,text_off,accent,accent_hover,on_accent,entry,entry_border,box_border,track,knob,menu,menu_hover,placeholder;};
static Theme theme(bool dark,const std::string& acc){
 Col a,ah;if(acc=="green"){a=dark?col("#2fa572",{}):col("#2cc985",{});ah=dark?col("#106a43",{}):col("#0c955a",{});}else if(acc=="dark-blue"){a=dark?col("#1f538d",{}):col("#3a7ebf",{});ah=dark?col("#14375e",{}):col("#325882",{});}
 else if(acc.size()&&acc[0]=='#'){a=col(acc,{});ah={a.r*0.75,a.g*0.75,a.b*0.75,1};}else{a=dark?col("#1f6aa5",{}):col("#3a7ebf",{});ah=dark?col("#144870",{}):col("#325882",{});}
 if(dark)return {col("#242424",{}),col("#2b2b2b",{}),col("#333333",{}),col("#dce4ee",{}),col("#737373",{}),a,ah,col("#dce4ee",{}),col("#343638",{}),col("#565b5e",{}),col("#949a9f",{}),col("#4a4d50",{}),col("#dce4ee",{}),col("#2b2b2b",{}),col("#3c3f41",{}),col("#9e9e9e",{})};
 return {col("#ebebeb",{}),col("#dbdbdb",{}),col("#cfcfcf",{}),col("#1a1a1a",{}),col("#9e9e9e",{}),a,ah,col("#ffffff",{}),col("#f9f9fa",{}),col("#979da2",{}),col("#3e454a",{}),col("#939ba2",{}),col("#ffffff",{}),col("#f2f2f2",{}),col("#d7d8d9",{}),col("#7a7a7a",{})};}
struct Mask{std::vector<unsigned char> a;int w=0,h=0,asc=0;};
struct Cmd{int op;std::vector<double> n;std::string s;Col c;};
struct Wd{int id;std::string kind;double x=0,y=0,w=0,h=0;std::string text,placeholder;double value=0,minv=0,maxv=1,steps=0;bool checked=false,hover=false,pressed=false,visible=true,enabled=true,open=false,password=false,bold=false;
 int clicks=0,changes=0,group=0;z5::Ref command;std::vector<std::string> options;size_t cursor=0;double radius=-1,font=14,scroll=0;std::string fg,hover_col,text_col,border_col,bg_col;std::vector<Cmd> cmds;double clx=-1,cly=-1,z=0;std::vector<unsigned char> layer;bool dirty=true;int lx=0,ly=0,lw=0,lh=0;};
struct App{double w,h,s=1;int pw=0,ph=0;std::vector<unsigned char> px;std::vector<Wd> ws;int next=1,focus=0,press=0,drag=0,menu=0;bool dark=true;std::string accent="blue",bg;double mx=-1,my=-1,last=0;bool open=false;int cursor_kind=-1;};
static std::map<long long,App> apps;static long long next_app=1;
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
template<class F> static F opt(const char* n){static std::map<std::string,void*> c;auto it=c.find(n);if(it!=c.end())return reinterpret_cast<F>(it->second);void* p=dlsym(zg::bridge(),n);c[n]=p;return reinterpret_cast<F>(p);}
// ---- drawing (device pixels) ----
static double cx0,cy0,cx1,cy1;
static void noclip(App& a){cx0=0;cy0=0;cx1=a.pw;cy1=a.ph;}
static inline void blend(App& a,int x,int y,Col c,double cov){if(x<cx0||y<cy0||x>=cx1||y>=cy1||cov<=0)return;double al=c.a*std::min(1.0,cov);if(al<=0)return;unsigned char* p=&a.px[((size_t)y*a.pw+x)*4];p[0]=(unsigned char)(p[0]+(c.r*255-p[0])*al+0.5);p[1]=(unsigned char)(p[1]+(c.g*255-p[1])*al+0.5);p[2]=(unsigned char)(p[2]+(c.b*255-p[2])*al+0.5);p[3]=255;}
static void rrect(App& a,double x,double y,double w,double h,double r,Col c){double s=a.s;x*=s;y*=s;w*=s;h*=s;r*=s;if(w<=0||h<=0)return;r=std::max(0.0,std::min(r,std::min(w,h)/2));double hx=w/2,hy=h/2,mx=x+hx,my=y+hy;
 int X0=(int)std::floor(x),Y0=(int)std::floor(y),X1=(int)std::ceil(x+w),Y1=(int)std::ceil(y+h);
 for(int py=Y0;py<Y1;py++)for(int px=X0;px<X1;px++){double qx=std::fabs(px+0.5-mx)-(hx-r),qy=std::fabs(py+0.5-my)-(hy-r);double ox=std::max(qx,0.0),oy=std::max(qy,0.0);double d=std::sqrt(ox*ox+oy*oy)+std::min(std::max(qx,qy),0.0)-r;double cov=0.5-d;if(cov>1)cov=1;blend(a,px,py,c,cov);}}
static void rrect_border(App& a,double x,double y,double w,double h,double r,double bw,Col fill,Col border){if(bw>0){rrect(a,x,y,w,h,r,border);rrect(a,x+bw,y+bw,w-2*bw,h-2*bw,std::max(0.0,r-bw),fill);}else rrect(a,x,y,w,h,r,fill);}
static std::map<std::string,Mask> masks;
static const Mask& text_mask(App& a,const std::string& t,double size,bool bold){std::string key=t+"\x01"+std::to_string((int)(size*a.s*4))+(bold?"b":"");auto it=masks.find(key);if(it!=masks.end())return it->second;if(masks.size()>800)masks.clear();Mask m;
 auto f=opt<int(*)(const char*,double,int,unsigned char**,int*,int*,int*)>("zg_text_mask");unsigned char* buf=nullptr;
 if(f&&!t.empty()&&f(t.c_str(),size*a.s,bold?1:0,&buf,&m.w,&m.h,&m.asc)==0&&buf){m.a.assign(buf,buf+(size_t)m.w*m.h);free(buf);}
 else{m.w=(int)(t.size()*size*0.55*a.s);m.h=(int)(size*1.3*a.s);m.asc=(int)(size*a.s);}
 return masks.emplace(key,std::move(m)).first->second;}
static double text_w(App& a,const std::string& t,double size,bool bold=false){if(t.empty())return 0;return text_mask(a,t,size,bold).w/a.s;}
static double text_h(App& a,double size){return text_mask(a,"Ag",size,false).h/a.s;}
// draws text with its top-left at (x,y) in points
static void draw_text(App& a,const std::string& t,double x,double y,double size,bool bold,Col c){if(t.empty())return;const Mask& m=text_mask(a,t,size,bold);if(m.a.empty())return;int X=(int)std::lround(x*a.s),Y=(int)std::lround(y*a.s);
 for(int j=0;j<m.h;j++)for(int i=0;i<m.w;i++){unsigned char v=m.a[(size_t)j*m.w+i];if(v)blend(a,X+i,Y+j,c,v/255.0);}}
static void text_mid(App& a,const std::string& t,double x,double y,double w,double h,double size,bool bold,Col c,int align=1){double tw=text_w(a,t,size,bold),th=text_h(a,size);double tx=align==0?x:align==2?x+w-tw:x+(w-tw)/2;draw_text(a,t,tx,y+(h-th)/2,size,bold,c);}
static void circle(App& a,double cx,double cy,double r,Col c){rrect(a,cx-r,cy-r,2*r,2*r,r,c);}
static void line(App& a,double x0,double y0,double x1,double y1,double wdt,Col c){double s=a.s;x0*=s;y0*=s;x1*=s;y1*=s;wdt*=s;int X0=(int)std::floor(std::min(x0,x1)-wdt),X1=(int)std::ceil(std::max(x0,x1)+wdt),Y0=(int)std::floor(std::min(y0,y1)-wdt),Y1=(int)std::ceil(std::max(y0,y1)+wdt);double dx=x1-x0,dy=y1-y0,L=dx*dx+dy*dy;
 for(int py=Y0;py<Y1;py++)for(int px=X0;px<X1;px++){double qx=px+0.5-x0,qy=py+0.5-y0;double t=L>0?std::max(0.0,std::min(1.0,(qx*dx+qy*dy)/L)):0;double ex=qx-t*dx,ey=qy-t*dy;double d=std::sqrt(ex*ex+ey*ey)-wdt/2;blend(a,px,py,c,0.5-d);}}
static void ring(App& a,double cx,double cy,double r,double wd,Col c){double s=a.s;cx*=s;cy*=s;r*=s;wd*=s;int X0=(int)std::floor(cx-r-1),X1=(int)std::ceil(cx+r+1),Y0=(int)std::floor(cy-r-1),Y1=(int)std::ceil(cy+r+1);
 for(int py=Y0;py<Y1;py++)for(int px=X0;px<X1;px++){double dx=px+0.5-cx,dy=py+0.5-cy;double d=std::fabs(std::sqrt(dx*dx+dy*dy)-(r-wd/2))-wd/2;blend(a,px,py,c,0.5-d);}}
static void poly(App& a,const std::vector<double>& p,double ox,double oy,Col c){size_t n=p.size()/2;if(n<3)return;double s=a.s;std::vector<double> X(n),Y(n);double x0=1e18,x1=-1e18,y0=1e18,y1=-1e18;
 for(size_t i=0;i<n;i++){X[i]=(p[2*i]+ox)*s;Y[i]=(p[2*i+1]+oy)*s;x0=std::min(x0,X[i]);x1=std::max(x1,X[i]);y0=std::min(y0,Y[i]);y1=std::max(y1,Y[i]);}
 int X0=(int)std::floor(x0),X1=(int)std::ceil(x1)+1,Y0=(int)std::floor(y0),Y1=(int)std::ceil(y1);int W=X1-X0;if(W<=0)return;std::vector<double> cov(W);std::vector<double> xs;const int SS=5;
 for(int py=Y0;py<Y1;py++){std::fill(cov.begin(),cov.end(),0.0);for(int k=0;k<SS;k++){double sy=py+(k+0.5)/SS;xs.clear();for(size_t i=0,j=n-1;i<n;j=i++){if((Y[i]<=sy)!=(Y[j]<=sy))xs.push_back(X[i]+(sy-Y[i])/(Y[j]-Y[i])*(X[j]-X[i]));}
   std::sort(xs.begin(),xs.end());for(size_t q=0;q+1<xs.size();q+=2){double xa=xs[q]-X0,xb=xs[q+1]-X0;if(xb<=xa)continue;int ia=(int)std::floor(xa),ib=(int)std::floor(xb);if(ia<0)ia=0;if(ib>=W)ib=W-1;
    if(ia==ib)cov[ia]+=(xb-xa)/SS;else{cov[ia]+=(ia+1-xa)/SS;for(int m=ia+1;m<ib;m++)cov[m]+=1.0/SS;cov[ib]+=(xb-ib)/SS;}}}
  for(int i=0;i<W;i++)if(cov[i]>0)blend(a,X0+i,py,c,cov[i]);}}
// ---- images: PNG is decoded here (inflate + filters); other formats are converted with sips / ffmpeg / ImageMagick ----
struct Img{int w=0,h=0;std::vector<unsigned char> px;bool ok=false;};
namespace zpng{
struct Bits{const unsigned char* p;size_t n,i;unsigned bb;int bc;int bit(){if(bc==0){if(i>=n)throw 1;bb=p[i++];bc=8;}int b=bb&1;bb>>=1;bc--;return b;}unsigned bits(int k){unsigned v=0;for(int j=0;j<k;j++)v|=(unsigned)bit()<<j;return v;}};
struct Huff{int cnt[16];std::vector<int> sym;};
static void build(Huff& h,const int* len,int n){for(int i=0;i<16;i++)h.cnt[i]=0;h.sym.assign(n,0);for(int i=0;i<n;i++)h.cnt[len[i]]++;h.cnt[0]=0;int off[16];off[1]=0;for(int i=1;i<15;i++)off[i+1]=off[i]+h.cnt[i];for(int i=0;i<n;i++)if(len[i])h.sym[off[len[i]]++]=i;}
static int decode(Bits& b,const Huff& h){int code=0,first=0,index=0;for(int l=1;l<16;l++){code|=b.bit();int c=h.cnt[l];if(code-c<first)return h.sym[index+(code-first)];index+=c;first+=c;first<<=1;code<<=1;}throw 2;}
static bool inflate(const unsigned char* d,size_t n,std::vector<unsigned char>& out){
 static const int lb[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
 static const int le[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
 static const int db[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
 static const int de[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
 try{Bits b{d,n,0,0,0};int last;
  do{last=b.bit();int type=(int)b.bits(2);
   if(type==0){b.bc=0;if(b.i+4>n)return false;size_t len=d[b.i]|(d[b.i+1]<<8);b.i+=4;if(b.i+len>n)return false;out.insert(out.end(),d+b.i,d+b.i+len);b.i+=len;}
   else if(type==1||type==2){Huff L,D;int len[320]={0};
    if(type==1){for(int i=0;i<144;i++)len[i]=8;for(int i=144;i<256;i++)len[i]=9;for(int i=256;i<280;i++)len[i]=7;for(int i=280;i<288;i++)len[i]=8;build(L,len,288);for(int i=0;i<30;i++)len[i]=5;build(D,len,30);}
    else{int nl=(int)b.bits(5)+257,nd=(int)b.bits(5)+1,nc=(int)b.bits(4)+4;static const int ord[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};int cl[19]={0};for(int i=0;i<nc;i++)cl[ord[i]]=(int)b.bits(3);Huff C;build(C,cl,19);
     int i=0;while(i<nl+nd){int sy=decode(b,C);if(sy<16)len[i++]=sy;else{int rep=0,v=0;if(sy==16){if(i==0)return false;v=len[i-1];rep=3+(int)b.bits(2);}else if(sy==17)rep=3+(int)b.bits(3);else rep=11+(int)b.bits(7);if(i+rep>nl+nd)return false;while(rep--)len[i++]=v;}}
     build(L,len,nl);build(D,len+nl,nd);}
    while(true){int sy=decode(b,L);if(sy<256)out.push_back((unsigned char)sy);else if(sy==256)break;else{sy-=257;if(sy>=29)return false;int ln=lb[sy]+(int)b.bits(le[sy]);int ds=decode(b,D);if(ds>=30)return false;size_t dist=db[ds]+b.bits(de[ds]);if(dist>out.size())return false;size_t st=out.size()-dist;for(int k=0;k<ln;k++)out.push_back(out[st+k]);}}}
   else return false;
  }while(!last);return true;}catch(...){return false;}}
static bool png(const std::string& data,Img& im){const unsigned char* d=(const unsigned char*)data.data();size_t n=data.size();
 if(n<8||memcmp(d,"\x89PNG\r\n\x1a\n",8))return false;
 auto u32=[&](size_t k){return (unsigned)d[k]<<24|(unsigned)d[k+1]<<16|(unsigned)d[k+2]<<8|(unsigned)d[k+3];};
 size_t i=8;int W=0,H=0,bd=0,ct=0,il=0;std::vector<unsigned char> idat,pal,trns;
 while(i+12<=n){size_t len=u32(i);if(i+12+len>n)return false;std::string type((const char*)d+i+4,4);const unsigned char* c=d+i+8;
  if(type=="IHDR"&&len>=13){W=(int)u32(i+8);H=(int)u32(i+12);bd=c[8];ct=c[9];il=c[12];}
  else if(type=="PLTE")pal.assign(c,c+len);else if(type=="tRNS")trns.assign(c,c+len);else if(type=="IDAT")idat.insert(idat.end(),c,c+len);else if(type=="IEND")break;
  i+=12+len;}
 if(W<=0||H<=0||W>16384||H>16384||idat.size()<3)return false;
 int ch=ct==0?1:ct==2?3:ct==3?1:ct==4?2:ct==6?4:0;if(!ch)return false;if(!(bd==8||bd==16||(bd<8&&(ct==0||ct==3))))return false;
 std::vector<unsigned char> raw;raw.reserve((size_t)W*H*ch+H);if(!inflate(idat.data()+2,idat.size()-2,raw))return false;
 int bpp=std::max(1,ch*bd/8);im.w=W;im.h=H;im.px.assign((size_t)W*H*4,0);size_t pos=0;
 auto pass=[&](int x0,int y0,int dx,int dy)->bool{int pw=(W-x0+dx-1)/dx,ph=(H-y0+dy-1)/dy;if(pw<=0||ph<=0)return true;size_t stride=((size_t)pw*ch*bd+7)/8;std::vector<unsigned char> prev(stride,0),cur(stride);
  for(int y=0;y<ph;y++){if(pos+1+stride>raw.size())return false;int f=raw[pos++];memcpy(cur.data(),&raw[pos],stride);pos+=stride;
   for(size_t k=0;k<stride;k++){int a=k>=(size_t)bpp?cur[k-bpp]:0,b=prev[k],c=k>=(size_t)bpp?prev[k-bpp]:0;int v=cur[k];
    if(f==1)v+=a;else if(f==2)v+=b;else if(f==3)v+=(a+b)/2;else if(f==4){int p=a+b-c,pa=std::abs(p-a),pb=std::abs(p-b),pc=std::abs(p-c);v+=(pa<=pb&&pa<=pc)?a:(pb<=pc?b:c);}cur[k]=(unsigned char)v;}
   for(int x=0;x<pw;x++){auto smp=[&](int ci)->int{if(bd==8)return cur[(size_t)x*ch+ci];if(bd==16)return cur[((size_t)x*ch+ci)*2];size_t bit=(size_t)x*bd;return (cur[bit/8]>>(8-bd-bit%8))&((1<<bd)-1);};
    int r,g,bl,al=255;
    if(ct==3){int ix=smp(0);if((size_t)ix*3+2<pal.size()){r=pal[ix*3];g=pal[ix*3+1];bl=pal[ix*3+2];}else r=g=bl=0;if((size_t)ix<trns.size())al=trns[ix];}
    else if(ct==0||ct==4){int v=smp(0);if(ct==0&&trns.size()>=2&&bd<=8&&v==trns[1])al=0;if(bd<8)v=v*255/((1<<bd)-1);r=g=bl=v;if(ct==4)al=smp(1);}
    else{r=smp(0);g=smp(1);bl=smp(2);if(ct==6)al=smp(3);}
    size_t o=((size_t)(y0+y*dy)*W+(x0+x*dx))*4;im.px[o]=(unsigned char)r;im.px[o+1]=(unsigned char)g;im.px[o+2]=(unsigned char)bl;im.px[o+3]=(unsigned char)al;}
   std::swap(prev,cur);}return true;};
 bool ok=il==0?pass(0,0,1,1):(pass(0,0,8,8)&&pass(4,0,8,8)&&pass(0,4,4,8)&&pass(2,0,4,4)&&pass(0,2,2,4)&&pass(1,0,2,2)&&pass(0,1,1,2));
 im.ok=ok;return ok;}
}
static std::map<std::string,Img> images;
static std::string file_bytes(const std::string& p){std::ifstream f(p,std::ios::binary);if(!f)return "";return std::string(std::istreambuf_iterator<char>(f),{});}
static const Img& image(const std::string& path){auto it=images.find(path);if(it!=images.end())return it->second;Img im;std::string data=file_bytes(path);
 if(!zpng::png(data,im)&&!data.empty()){const char* td=getenv("TMPDIR");std::string tmp=std::string(td&&*td?td:"/tmp")+"/zl-img-"+std::to_string(getpid())+"-"+std::to_string(images.size())+".png";
  auto q=[](const std::string& x){std::string o="'";for(char c:x){if(c=='\'')o+="'\\''";else o+=c;}return o+"'";};
  const std::string cmds[]={"sips -s format png "+q(path)+" --out "+q(tmp),"ffmpeg -loglevel quiet -y -i "+q(path)+" -frames:v 1 "+q(tmp),"convert "+q(path+"[0]")+" "+q(tmp),"magick "+q(path+"[0]")+" "+q(tmp)};
  for(auto& c:cmds){if(std::system((c+" >/dev/null 2>&1").c_str())==0){im=Img();if(zpng::png(file_bytes(tmp),im))break;}}
  std::remove(tmp.c_str());}
 if(!im.ok){im=Img();std::fprintf(stderr,"zgraphics: image could not be loaded: %s\n",path.c_str());}
 return images.emplace(path,std::move(im)).first->second;}
// resized copies (premultiplied, device pixels); a tent filter: smooth when enlarging, averages when shrinking
struct Scaled{int w=0,h=0;std::vector<float> px;};
static std::map<std::string,Scaled> scaled_cache;
static void resample(const std::vector<float>& src,int sw,int sh,int dw,int dh,bool horiz,std::vector<float>& dst){int n=horiz?sw:sh,m=horiz?dw:dh;dst.assign((size_t)(horiz?dw*sh:sw*dh)*4,0.f);double sc=(double)n/m,sup=std::max(1.0,sc);
 for(int o=0;o<m;o++){double c=(o+0.5)*sc-0.5;int i0=(int)std::floor(c-sup),i1=(int)std::ceil(c+sup);std::vector<std::pair<int,float>> wt;float tot=0;for(int i=i0;i<=i1;i++){double w=1.0-std::fabs(i-c)/sup;if(w<=0)continue;int ii=std::max(0,std::min(n-1,i));wt.push_back({ii,(float)w});tot+=(float)w;}if(tot<=0)continue;
  int other=horiz?sh:dw;for(int k=0;k<other;k++){float acc[4]={0,0,0,0};for(auto& p:wt){size_t si=horiz?((size_t)k*sw+p.first)*4:((size_t)p.first*sw+k)*4;for(int ch=0;ch<4;ch++)acc[ch]+=src[si+ch]*p.second;}size_t di=horiz?((size_t)k*dw+o)*4:((size_t)o*dw+k)*4;for(int ch=0;ch<4;ch++)dst[di+ch]=acc[ch]/tot;}}}
static const Scaled& scaled_image(const std::string& path,const Img& im,int dw,int dh){std::string key=path+"\x01"+std::to_string(dw)+"x"+std::to_string(dh);auto it=scaled_cache.find(key);if(it!=scaled_cache.end())return it->second;if(scaled_cache.size()>600)scaled_cache.clear();
 std::vector<float> src((size_t)im.w*im.h*4);for(size_t i=0;i<(size_t)im.w*im.h;i++){float a=im.px[i*4+3]/255.f;src[i*4]=im.px[i*4]/255.f*a;src[i*4+1]=im.px[i*4+1]/255.f*a;src[i*4+2]=im.px[i*4+2]/255.f*a;src[i*4+3]=a;}
 std::vector<float> tmp;Scaled s;s.w=dw;s.h=dh;resample(src,im.w,im.h,dw,im.h,true,tmp);resample(tmp,dw,im.h,dw,dh,false,s.px);return scaled_cache.emplace(key,std::move(s)).first->second;}
// draws an image with its top-left at (x,y), w x h points (0 = natural size), opacity 0..1
static void draw_image(App& a,const std::string& path,double x,double y,double w,double h,double opacity=1){const Img& im=image(path);
 if(!im.ok){if(w<=0)w=64;if(h<=0)h=64;rrect(a,x,y,w,h,4,{0.5,0.5,0.5,0.35});line(a,x+6,y+6,x+w-6,y+h-6,2,{0.9,0.3,0.3,0.8});line(a,x+w-6,y+6,x+6,y+h-6,2,{0.9,0.3,0.3,0.8});return;}
 if(w<=0&&h<=0){w=im.w;h=im.h;}else if(w<=0)w=h*im.w/im.h;else if(h<=0)h=w*im.h/im.w;
 int X=(int)std::lround(x*a.s),Y=(int)std::lround(y*a.s),dw=(int)std::lround(w*a.s),dh=(int)std::lround(h*a.s);if(dw<=0||dh<=0||dw>8192||dh>8192)return;
 const Scaled& sc=scaled_image(path,im,dw,dh);float op=(float)std::max(0.0,std::min(1.0,opacity));
 int x0=std::max(X,(int)cx0),y0=std::max(Y,(int)cy0),x1=std::min(X+dw,(int)std::ceil(cx1)),y1=std::min(Y+dh,(int)std::ceil(cy1));
 for(int py=y0;py<y1;py++)for(int px=x0;px<x1;px++){const float* s=&sc.px[((size_t)(py-Y)*dw+(px-X))*4];float al=s[3]*op;if(al<=0.001f)continue;unsigned char* p=&a.px[((size_t)py*a.pw+px)*4];
  for(int ch=0;ch<3;ch++){float v=p[ch]*(1-al)+s[ch]*op*255.f;p[ch]=(unsigned char)std::max(0.f,std::min(255.f,v+0.5f));}p[3]=255;}}
static void run_cmds(App& a,Wd& w){for(auto& c:w.cmds){auto& n=c.n;double X=w.x,Y=w.y;auto N=[&](size_t i){return i<n.size()?n[i]:0.0;};
 switch(c.op){case 1:rrect(a,X+N(0),Y+N(1),N(2),N(3),N(4),c.c);break;case 2:circle(a,X+N(0),Y+N(1),N(2),c.c);break;case 3:ring(a,X+N(0),Y+N(1),N(2),N(3),c.c);break;
  case 4:poly(a,n,X,Y,c.c);break;case 5:line(a,X+N(0),Y+N(1),X+N(2),Y+N(3),N(4),c.c);break;
  case 6:{size_t m=(n.size()-2)/2;double wd=n[0];bool closed=n[1]>0;for(size_t i=0;i+1<m;i++)line(a,X+n[2+2*i],Y+n[3+2*i],X+n[4+2*i],Y+n[5+2*i],wd,c.c);if(closed&&m>2)line(a,X+n[2+2*(m-1)],Y+n[3+2*(m-1)],X+n[2],Y+n[3],wd,c.c);break;}
  case 8:draw_image(a,c.s,X+N(0),Y+N(1),N(2),N(3),n.size()>4?N(4):1.0);break;
  case 7:{double sz=N(2);int al=(int)N(4);if(al==1)text_mid(a,c.s,X+N(0)-500,Y+N(1),1000,0,sz,N(3)>0,c.c);else draw_text(a,c.s,X+N(0)-(al==2?text_w(a,c.s,sz,N(3)>0):0),Y+N(1),sz,N(3)>0,c.c);break;}}}}
// ---- utf-8 helpers ----
static size_t prev_cp(const std::string& s,size_t i){if(!i)return 0;i--;while(i>0&&((unsigned char)s[i]&0xC0)==0x80)i--;return i;}
static size_t next_cp(const std::string& s,size_t i){if(i>=s.size())return s.size();i++;while(i<s.size()&&((unsigned char)s[i]&0xC0)==0x80)i++;return i;}
static std::string shown(const Wd& w){if(!w.password)return w.text;std::string o;for(size_t i=0;i<w.text.size();i=next_cp(w.text,i))o+="\xE2\x80\xA2";return o;}
static size_t shown_index(const Wd& w,size_t byte){if(!w.password)return byte;size_t n=0;for(size_t i=0;i<byte&&i<w.text.size();i=next_cp(w.text,i))n++;return n*3;}
// ---- widgets ----
static Wd* find(App& a,int id){for(auto& w:a.ws)if(w.id==id)return &w;return nullptr;}
static Col pick(const std::string& h,Col def){return col(h,def);}
static void call_back(Wd& w,z5::VL args){if(!w.command)return;auto l=make(V::List);l->a=args;if(w.command->k==V::Text)invoke(w.command->s,z5_nil(),l);else z5_callvalue(w.command,l);}
static bool inside(const Wd& w,double x,double y){return w.visible&&x>=w.x&&y>=w.y&&x<w.x+w.w&&y<w.y+w.h;}
static double ent_pad=10;
static std::vector<std::string> lines_of(const std::string& t){std::vector<std::string> o;size_t b=0;while(true){size_t e=t.find('\n',b);if(e==std::string::npos){o.push_back(t.substr(b));break;}o.push_back(t.substr(b,e-b));b=e+1;}return o;}
static size_t cursor_at(App& a,Wd& w,double x,double y){double size=w.font;
 if(w.kind=="textbox"){double lh=text_h(a,size)*1.25;auto ls=lines_of(w.text);int li=(int)std::floor((y-w.y-6+w.scroll)/lh);if(li<0)li=0;if(li>=(int)ls.size())li=(int)ls.size()-1;size_t base=0;for(int k=0;k<li;k++)base+=ls[k].size()+1;const std::string& L=ls[li];size_t best=0;double bd=1e9;for(size_t i=0;;i=next_cp(L,i)){double d=std::fabs(w.x+ent_pad+text_w(a,L.substr(0,i),size)-x);if(d<bd){bd=d;best=i;}if(i>=L.size())break;}return base+best;}
 std::string t=shown(w);double off=w.scroll;size_t best=0;double bd=1e9;for(size_t i=0;;i=next_cp(w.text,i)){double d=std::fabs(w.x+ent_pad-off+text_w(a,t.substr(0,shown_index(w,i)),size)-x);if(d<bd){bd=d;best=i;}if(i>=w.text.size())break;}return best;}
static void draw(App& a){const Theme T=theme(a.dark,a.accent);noclip(a);Col bg=pick(a.bg,T.bg);for(size_t i=0;i<a.px.size();i+=4){a.px[i]=(unsigned char)(bg.r*255);a.px[i+1]=(unsigned char)(bg.g*255);a.px[i+2]=(unsigned char)(bg.b*255);a.px[i+3]=255;}
 bool blink=std::fmod(now(),1.0)<0.6;Wd* menu=nullptr;
 std::vector<Wd*> order;for(auto& x:a.ws)order.push_back(&x);std::stable_sort(order.begin(),order.end(),[](Wd* p,Wd* q){return p->z<q->z;});bool dyn=false;
 for(Wd* wp:order){Wd& w=*wp;if(!w.visible)continue;noclip(a);double r=w.radius>=0?w.radius:6;Col acc=pick(w.fg,T.accent),acch=pick(w.hover_col,T.accent_hover);Col tc=pick(w.text_col,T.text);if(!w.enabled)tc=T.text_off;
  if(w.kind=="canvas"){double s=a.s;cx0=std::max(0.0,w.x*s);cy0=std::max(0.0,w.y*s);cx1=std::min((double)a.pw,(w.x+w.w)*s);cy1=std::min((double)a.ph,(w.y+w.h)*s);
   int X0=(int)cx0,Y0=(int)cy0,X1=(int)std::ceil(cx1),Y1=(int)std::ceil(cy1);if(X1<=X0||Y1<=Y0){noclip(a);continue;}
   if(w.dirty||dyn||w.lx!=X0||w.ly!=Y0||w.lw!=X1-X0||w.lh!=Y1-Y0){run_cmds(a,w);w.lx=X0;w.ly=Y0;w.lw=X1-X0;w.lh=Y1-Y0;w.layer.resize((size_t)w.lw*w.lh*4);for(int y=0;y<w.lh;y++)memcpy(&w.layer[(size_t)y*w.lw*4],&a.px[((size_t)(Y0+y)*a.pw+X0)*4],(size_t)w.lw*4);w.dirty=dyn;}
   else for(int y=0;y<w.lh;y++)memcpy(&a.px[((size_t)(Y0+y)*a.pw+X0)*4],&w.layer[(size_t)y*w.lw*4],(size_t)w.lw*4);
   noclip(a);continue;}
  if(w.kind=="image"){draw_image(a,w.text,w.x,w.y,w.w,w.h,w.value);dyn=true;noclip(a);continue;}
  if(w.kind=="frame"){rrect_border(a,w.x,w.y,w.w,w.h,r,w.border_col.empty()?0:2,pick(w.fg,T.frame),pick(w.border_col,T.entry_border));}
  else if(w.kind=="label"){Col lb=pick(w.fg,{0,0,0,0});if(lb.a>0)rrect(a,w.x,w.y,w.w,w.h,r,lb);text_mid(a,w.text,w.x,w.y,w.w,w.h,w.font,w.bold,tc,w.value<0?0:w.value>0?2:1);}
  else if(w.kind=="button"){Col c=w.enabled?((w.hover||w.pressed)?acch:acc):T.track;rrect_border(a,w.x,w.y,w.w,w.h,r,w.border_col.empty()?0:2,c,pick(w.border_col,T.entry_border));text_mid(a,w.text,w.x,w.y,w.w,w.h,w.font,w.bold,w.text_col.empty()?(w.enabled?T.on_accent:T.text_off):tc);}
  else if(w.kind=="entry"||w.kind=="textbox"){bool f=a.focus==w.id;rrect_border(a,w.x,w.y,w.w,w.h,r,2,pick(w.bg_col,T.entry),f?acc:pick(w.border_col,T.entry_border));
   double s=a.s;cx0=(w.x+4)*s;cy0=(w.y+2)*s;cx1=(w.x+w.w-4)*s;cy1=(w.y+w.h-2)*s;double th=text_h(a,w.font);
   if(w.kind=="entry"){std::string t=shown(w);double cxp=text_w(a,t.substr(0,shown_index(w,w.cursor)),w.font);double room=w.w-2*ent_pad;if(cxp-w.scroll>room)w.scroll=cxp-room;if(cxp-w.scroll<0)w.scroll=cxp;if(w.scroll<0)w.scroll=0;
    double ty=w.y+(w.h-th)/2;if(t.empty()&&!f)draw_text(a,w.placeholder,w.x+ent_pad,ty,w.font,false,T.placeholder);else draw_text(a,t,w.x+ent_pad-w.scroll,ty,w.font,w.bold,tc);
    if(f&&blink)rrect(a,w.x+ent_pad-w.scroll+cxp,ty+1,1.5,th-2,0,tc);}
   else{auto ls=lines_of(w.text);double lh=th*1.25;size_t base=0;int cl=0;size_t cc=0;for(size_t k=0;k<ls.size();k++){if(w.cursor>=base&&w.cursor<=base+ls[k].size()){cl=(int)k;cc=w.cursor-base;}base+=ls[k].size()+1;}
    double cy=w.y+6+cl*lh;if(cy-w.scroll+lh>w.y+w.h-4)w.scroll=cy+lh-(w.y+w.h-4);if(cy-w.scroll<w.y+6)w.scroll=cy-(w.y+6);if(w.scroll<0)w.scroll=0;
    if(w.text.empty()&&!f)draw_text(a,w.placeholder,w.x+ent_pad,w.y+6,w.font,false,T.placeholder);
    for(size_t k=0;k<ls.size();k++){double ly=w.y+6+k*lh-w.scroll;if(ly+lh<w.y||ly>w.y+w.h)continue;draw_text(a,ls[k],w.x+ent_pad,ly,w.font,w.bold,tc);}
    if(f&&blink)rrect(a,w.x+ent_pad+text_w(a,ls[cl].substr(0,cc),w.font),cy-w.scroll+1,1.5,th-2,0,tc);}
   noclip(a);}
  else if(w.kind=="checkbox"){double bs=w.h;Col b=w.checked?acc:pick(w.border_col,T.box_border);if(w.hover&&!w.checked)b=acch;rrect_border(a,w.x,w.y,bs,bs,r,w.checked?0:3,w.checked?(w.hover?acch:acc):pick(w.bg_col,T.bg),b);
   if(w.checked){line(a,w.x+bs*0.27,w.y+bs*0.52,w.x+bs*0.43,w.y+bs*0.68,bs*0.12,T.on_accent);line(a,w.x+bs*0.43,w.y+bs*0.68,w.x+bs*0.74,w.y+bs*0.33,bs*0.12,T.on_accent);}
   draw_text(a,w.text,w.x+bs+8,w.y+(bs-text_h(a,w.font))/2,w.font,w.bold,tc);}
  else if(w.kind=="radio"){double bs=w.h;circle(a,w.x+bs/2,w.y+bs/2,bs/2,w.checked?(w.hover?acch:acc):(w.hover?acch:pick(w.border_col,T.box_border)));circle(a,w.x+bs/2,w.y+bs/2,w.checked?bs/2-6:bs/2-3,pick(w.bg_col,T.bg));
   draw_text(a,w.text,w.x+bs+8,w.y+(bs-text_h(a,w.font))/2,w.font,w.bold,tc);}
  else if(w.kind=="switch"){double tw=36,th=18,ty=w.y+(w.h-th)/2;rrect(a,w.x,ty,tw,th,th/2,w.checked?acc:T.track);double k=th-6;double kx=w.checked?w.x+tw-3-k:w.x+3;circle(a,kx+k/2,ty+th/2,k/2+(w.hover?1:0),T.knob);
   draw_text(a,w.text,w.x+tw+10,w.y+(w.h-text_h(a,w.font))/2,w.font,w.bold,tc);}
  else if(w.kind=="slider"||w.kind=="progressbar"){double th=w.kind=="slider"?6:w.h,ty=w.y+(w.h-th)/2;double f=w.maxv>w.minv?(w.value-w.minv)/(w.maxv-w.minv):0;f=std::max(0.0,std::min(1.0,f));
   rrect(a,w.x,ty,w.w,th,th/2,pick(w.bg_col,T.track));if(f>0)rrect(a,w.x,ty,std::max(th,w.w*f),th,th/2,acc);
   if(w.kind=="slider"){double kr=w.h/2;double kx=w.x+kr+(w.w-2*kr)*f;circle(a,kx,w.y+w.h/2,kr+((w.hover||a.drag==w.id)?1:0),(w.hover||a.drag==w.id)?acch:acc);}}
  else if(w.kind=="optionmenu"){rrect(a,w.x,w.y,w.w,w.h,r,w.hover||w.open?acch:acc);std::string t=w.options.empty()?w.text:w.options[(size_t)std::max(0.0,std::min((double)w.options.size()-1,w.value))];
   double s=a.s;cx0=w.x*s;cy0=w.y*s;cx1=(w.x+w.w-26)*s;cy1=(w.y+w.h)*s;text_mid(a,t,w.x+ent_pad,w.y,w.w,w.h,w.font,w.bold,T.on_accent,0);noclip(a);
   double ax=w.x+w.w-16,ay=w.y+w.h/2;line(a,ax-4,ay-2,ax,ay+2,1.6,T.on_accent);line(a,ax,ay+2,ax+4,ay-2,1.6,T.on_accent);if(w.open)menu=&w;}
 }
 if(menu){Wd& w=*menu;double ih=w.h,mh=ih*w.options.size()+8;rrect(a,w.x,w.y+w.h+4,w.w,mh,6,T.menu);rrect_border(a,w.x,w.y+w.h+4,w.w,mh,6,1,T.menu,T.entry_border);
  for(size_t i=0;i<w.options.size();i++){double iy=w.y+w.h+8+i*ih;bool hv=a.mx>=w.x&&a.mx<w.x+w.w&&a.my>=iy&&a.my<iy+ih;if(hv)rrect(a,w.x+4,iy,w.w-8,ih,4,T.menu_hover);text_mid(a,w.options[i],w.x+ent_pad,iy,w.w,ih,w.font,false,T.text,0);}}}
static void set_cursor(App& a,int k){if(k==a.cursor_kind)return;a.cursor_kind=k;if(auto f=opt<void(*)(int)>("zg_cursor"))f(k);}
static void handle(App& a,int type,double x,double y,int code,const std::string& txt,std::vector<std::pair<int,z5::VL>>& cbs){
 auto hit=[&](double px,double py)->Wd*{Wd* best=nullptr;for(auto& w:a.ws)if(w.kind!="frame"&&w.kind!="image"&&inside(w,px,py)&&w.enabled&&(!best||w.z>=best->z))best=&w;return best;};
 auto slide=[&](Wd& w,double px){double kr=w.h/2;double f=(px-w.x-kr)/std::max(1.0,w.w-2*kr);f=std::max(0.0,std::min(1.0,f));double v=w.minv+f*(w.maxv-w.minv);if(w.steps>0){double st=(w.maxv-w.minv)/w.steps;v=w.minv+std::round((v-w.minv)/st)*st;}if(v!=w.value){w.value=v;w.changes++;}};
 if(type==1||type==2||type==3){a.mx=x;a.my=y;}
 if(type==1){for(auto& w:a.ws)w.hover=false;if(a.drag){if(auto w=find(a,a.drag))slide(*w,x);}
  Wd* h=nullptr;if(a.menu){if(auto m=find(a,a.menu)){if(x>=m->x&&x<m->x+m->w&&y>=m->y+m->h+4&&y<m->y+m->h+8+m->h*m->options.size()+4)h=m;}}
  if(!h)h=hit(x,y);if(h)h->hover=true;set_cursor(a,h?((h->kind=="entry"||h->kind=="textbox")?1:2):0);return;}
 if(type==2){if(a.menu){Wd* m=find(a,a.menu);a.menu=0;if(m){m->open=false;double top=m->y+m->h+8;if(x>=m->x&&x<m->x+m->w&&y>=top&&y<top+m->h*m->options.size()){int i=(int)((y-top)/m->h);if(i>=0&&i<(int)m->options.size()){m->value=i;m->changes++;cbs.push_back({m->id,{text(m->options[i])}});}return;}if(inside(*m,x,y))return;}}
  Wd* w=hit(x,y);a.press=w?w->id:0;int old=a.focus;a.focus=0;if(!w)return;w->pressed=true;
  if(w->kind=="entry"||w->kind=="textbox"){a.focus=w->id;w->cursor=cursor_at(a,*w,x,y);}
  if(w->kind=="slider"){a.drag=w->id;slide(*w,x);}(void)old;return;}
 if(type==3){Wd* w=hit(x,y);Wd* p=a.press?find(a,a.press):nullptr;if(p)p->pressed=false;
  if(a.drag){if(auto d=find(a,a.drag))cbs.push_back({d->id,{real(d->value)}});a.drag=0;}
  if(p&&w==p){if(p->kind=="button"){p->clicks++;cbs.push_back({p->id,{}});}
   else if(p->kind=="canvas"){p->clicks++;p->clx=x-p->x;p->cly=y-p->y;cbs.push_back({p->id,{real(p->clx),real(p->cly)}});}
   else if(p->kind=="checkbox"||p->kind=="switch"){p->checked=!p->checked;p->changes++;cbs.push_back({p->id,{z5_bool(p->checked)}});}
   else if(p->kind=="radio"){for(auto& o:a.ws)if(o.kind=="radio"&&o.group==p->group&&o.id!=p->id&&o.checked){o.checked=false;o.changes++;}if(!p->checked){p->checked=true;p->changes++;}cbs.push_back({p->id,{text(p->text)}});}
   else if(p->kind=="optionmenu"){p->open=!p->open;a.menu=p->open?p->id:0;}}
  a.press=0;return;}
 if(type==6){Wd* w=hit(a.mx,a.my);if(w&&w->kind=="textbox"){w->scroll=std::max(0.0,w->scroll-y*20);}return;}
 Wd* f=a.focus?find(a,a.focus):nullptr;if(!f)return;std::string& t=f->text;size_t& c=f->cursor;if(c>t.size())c=t.size();
 if(type==4){std::string in=txt;if(f->kind=="entry"){std::string o;for(char ch:in)if(ch!='\n'&&ch!='\r')o+=ch;in=o;}t.insert(c,in);c+=in.size();f->changes++;return;}
 if(type==5){switch(code){
  case 1:if(c>0){size_t p=prev_cp(t,c);t.erase(p,c-p);c=p;f->changes++;}break;
  case 2:if(c<t.size()){size_t n=next_cp(t,c);t.erase(c,n-c);f->changes++;}break;
  case 3:c=prev_cp(t,c);break; case 4:c=next_cp(t,c);break;
  case 5:if(f->kind=="textbox"){size_t ls=t.rfind('\n',c?c-1:0);ls=(c&&ls!=std::string::npos)?ls+1:0;if(c==0)ls=0;c=ls;}else c=0;break;
  case 6:if(f->kind=="textbox"){size_t le=t.find('\n',c);c=le==std::string::npos?t.size():le;}else c=t.size();break;
  case 7:if(f->kind=="textbox"){t.insert(c,"\n");c++;f->changes++;}else{f->clicks++;cbs.push_back({f->id,{text(t)}});}break;
  case 8:{int idx=-1;for(size_t i=0;i<a.ws.size();i++)if(a.ws[i].id==f->id)idx=(int)i;for(size_t k=1;k<=a.ws.size();k++){auto& o=a.ws[(idx+k)%a.ws.size()];if((o.kind=="entry"||o.kind=="textbox")&&o.visible&&o.enabled){a.focus=o.id;o.cursor=o.text.size();break;}}break;}
  case 9:a.focus=0;break;
  case 10:case 11:if(f->kind=="textbox"){size_t ls=c?t.rfind('\n',c-1):std::string::npos;size_t lstart=(ls==std::string::npos)?0:ls+1;size_t col=c-lstart;
   if(code==10){if(lstart==0)break;size_t ps=lstart>=2?t.rfind('\n',lstart-2):std::string::npos;size_t pstart=(ps==std::string::npos)?0:ps+1;size_t plen=lstart-1-pstart;c=pstart+std::min(col,plen);}
   else{size_t le=t.find('\n',c);if(le==std::string::npos)break;size_t nstart=le+1;size_t ne=t.find('\n',nstart);size_t nlen=(ne==std::string::npos?t.size():ne)-nstart;c=nstart+std::min(col,nlen);}}break;
 }}}
static bool update(App& a){if(!a.open)return false;std::vector<std::pair<int,z5::VL>> cbs;
 auto poll=opt<int(*)(int*,double*,double*,int*,char*,int)>("zg_poll");int running=zg::symbol<int(*)()>("zg_running")();
 if(poll){int type,code;double x,y;char buf[512];while(poll(&type,&x,&y,&code,buf,sizeof buf)){handle(a,type,x,y,code,buf,cbs);}}
 for(auto& cb:cbs){if(auto w=find(a,cb.first))call_back(*w,cb.second);}
 if(!running){a.open=false;return false;}
 draw(a);zg::symbol<int(*)(void*,int,int)>("zg_present")(a.px.data(),a.pw,a.ph);
 double t=now(),wait=1.0/60-(t-a.last);if(wait>0)std::this_thread::sleep_for(std::chrono::microseconds((long long)(wait*1e6)));a.last=now();return true;}
static App& app(V* v){auto it=apps.find(asint(v));if(it==apps.end())fail("zgraphics: the window is closed");return it->second;}
V* call(const std::string& s,z5::VL& a){
 if(s.rfind("__ui_",0)!=0)return nullptr;
 if(s=="__ui_open"){App ap;ap.w=num(a.at(0));ap.h=num(a.at(1));if(zg::symbol<int(*)(int,int,const char*)>("zg_open")((int)ap.w,(int)ap.h,show(a.at(2)).c_str()))fail("zgraphics: the window could not be opened");
  auto sc=opt<double(*)()>("zg_scale");ap.s=sc?std::max(1.0,sc()):1;ap.pw=(int)std::lround(ap.w*ap.s);ap.ph=(int)std::lround(ap.h*ap.s);ap.px.assign((size_t)ap.pw*ap.ph*4,0);ap.open=true;ap.last=now();auto id=next_app++;apps.emplace(id,std::move(ap));return integer(id);}
 if(s=="__ui_theme"){auto& ap=app(a.at(0));std::string m=show(a.at(1));if(m=="dark")ap.dark=true;else if(m=="light")ap.dark=false;else if(m=="system"){auto f=opt<int(*)()>("zg_dark");ap.dark=f?f():true;}if(a.size()>2&&show(a[2])!="")ap.accent=show(a[2]);if(a.size()>3)ap.bg=show(a[3]);return z5_nil();}
 if(s=="__ui_add"){auto& ap=app(a.at(0));Wd w;w.id=ap.next++;w.kind=show(a.at(1));w.x=num(a.at(2));w.y=num(a.at(3));w.w=num(a.at(4));w.h=num(a.at(5));w.text=a.size()>6?show(a[6]):"";
  if(w.kind=="image"){w.value=1;const Img& im=image(w.text);double iw=im.ok?im.w:64,ih=im.ok?im.h:64;if(w.w<=0&&w.h<=0){w.w=iw;w.h=ih;}else if(w.w<=0)w.w=w.h*iw/ih;else if(w.h<=0)w.h=w.w*ih/iw;}
  if(w.kind=="label"){w.value=-1;if(w.w<=0)w.w=text_w(ap,w.text,w.font)+8;if(w.h<=0)w.h=28;}
  if(w.w<=0)w.w=w.kind=="slider"||w.kind=="progressbar"?200:w.kind=="textbox"?200:w.kind=="checkbox"||w.kind=="radio"||w.kind=="switch"?text_w(ap,w.text,w.font)+60:140;
  if(w.h<=0)w.h=w.kind=="progressbar"?8:w.kind=="slider"?16:w.kind=="textbox"?200:w.kind=="checkbox"||w.kind=="radio"?24:w.kind=="switch"?24:28;
  if(w.kind=="progressbar"){w.value=0;}ap.ws.push_back(w);return integer(w.id);}
 if(s=="__ui_set"||s=="__ui_get"){auto& ap=app(a.at(0));Wd* w=find(ap,(int)asint(a.at(1)));if(!w)fail("zgraphics: this widget was removed");std::string p=show(a.at(2));bool set=s=="__ui_set";V* v=set?a.at(3):nullptr;
  auto S=[&](std::string& f){if(set){f=show(v);return (V*)z5_nil();}return text(f);};auto D=[&](double& f){if(set){f=num(v);return (V*)z5_nil();}return real(f);};auto B=[&](bool& f){if(set){f=z5_truth(v);return (V*)z5_nil();}return z5_bool(f);};
  if(p=="text"){if(set){w->text=show(v);if(w->cursor>w->text.size())w->cursor=w->text.size();if(w->kind=="label"&&w->w<text_w(ap,w->text,w->font)+8)w->w=text_w(ap,w->text,w->font)+8;return z5_nil();}return text(w->text);}
  if(p=="placeholder")return S(w->placeholder);if(p=="value")return D(w->value);if(p=="min")return D(w->minv);if(p=="max")return D(w->maxv);if(p=="steps")return D(w->steps);
  if(p=="checked")return B(w->checked);if(p=="visible")return B(w->visible);if(p=="enabled")return B(w->enabled);if(p=="password")return B(w->password);if(p=="bold"){auto r=B(w->bold);if(set&&w->kind=="label")w->w=std::max(w->w,text_w(ap,w->text,w->font,w->bold)+8);return r;}
  if(p=="x")return D(w->x);if(p=="y")return D(w->y);if(p=="width")return D(w->w);if(p=="height")return D(w->h);if(p=="radius")return D(w->radius);if(p=="font"){auto r=D(w->font);if(set&&w->kind=="label"){w->w=std::max(w->w,text_w(ap,w->text,w->font,w->bold)+8);w->h=std::max(w->h,text_h(ap,w->font)+8);}return r;}
  if(p=="color")return S(w->fg);if(p=="hover_color")return S(w->hover_col);if(p=="text_color")return S(w->text_col);if(p=="border_color")return S(w->border_col);if(p=="bg_color")return S(w->bg_col);
  if(p=="group"){if(set){w->group=(int)asint(v);return z5_nil();}return integer(w->group);}
  if(p=="command"){if(set){w->command=v;return z5_nil();}return w->command?(V*)w->command:z5_nil();}
  if(p=="options"){if(set){w->options.clear();if(v->k==V::List)for(auto x:v->a)w->options.push_back(show(x));return z5_nil();}auto l=make(V::List);for(auto& o:w->options)l->a.push_back(text(o));return l;}
  if(p=="focus"){if(set){ap.focus=z5_truth(v)?w->id:0;return z5_nil();}return z5_bool(ap.focus==w->id);}
  if(p=="clicks"){auto n=w->clicks;w->clicks=0;return integer(n);}if(p=="changes"){auto n=w->changes;w->changes=0;return integer(n);}
  if(p=="pressed")return z5_bool(w->pressed);if(p=="z")return D(w->z);if(p=="opacity")return D(w->value);if(p=="kind")return text(w->kind);if(p=="click_x")return real(w->clx);if(p=="click_y")return real(w->cly);
  fail("zgraphics: unknown setting '"+p+"'");}
 if(s=="__ui_draw"){auto& ap=app(a.at(0));Wd* w=find(ap,(int)asint(a.at(1)));if(!w)fail("zgraphics: this widget was removed");std::string op=show(a.at(2));
  w->dirty=true;if(op=="clear"){w->cmds.clear();return z5_nil();}
  static const std::map<std::string,int> ops={{"rect",1},{"circle",2},{"ring",3},{"poly",4},{"line",5},{"lines",6},{"text",7},{"image",8}};auto it=ops.find(op);if(it==ops.end())fail("zgraphics: unknown drawing '"+op+"'");
  Cmd c;c.op=it->second;c.c=col(show(a.at(3)),{0,0,0,1});for(size_t i=4;i<a.size();i++){V* v=a[i];if(v->k==V::List){for(auto x:v->a)c.n.push_back(num(x));}else if(v->k==V::Text&&(c.op==7||c.op==8)&&c.s.empty())c.s=v->s;else c.n.push_back(num(v));}
  w->cmds.push_back(std::move(c));return z5_nil();}
 if(s=="__ui_remove"){auto& ap=app(a.at(0));int id=(int)asint(a.at(1));ap.ws.erase(std::remove_if(ap.ws.begin(),ap.ws.end(),[&](const Wd& w){return w.id==id;}),ap.ws.end());return z5_nil();}
 if(s=="__ui_update"){return z5_bool(update(app(a.at(0))));}
 if(s=="__ui_image_size"){const Img& im=image(show(a.at(0)));auto l=make(V::List);l->a={integer(im.ok?im.w:0),integer(im.ok?im.h:0)};return l;}
 if(s=="__ui_mouse"){auto& ap=app(a.at(0));auto l=make(V::List);l->a={real(ap.mx),real(ap.my)};return l;}
 if(s=="__ui_close"){apps.erase(asint(a.at(0)));if(auto f=opt<void(*)()>("zg_close"))f();return z5_nil();}
 return nullptr;}
}

extern "C" Z5V* z5_call(const char*n,Z5V*args){
std::string s=n;
auto&a=args->a;no_kwargs(a,s);if(auto v=zg::call(s,a))return v;if(auto v=zui::call(s,a))return v;if(auto v=zre::call(s,a))return v;if(auto v=zargv::call(s,a))return v;if(auto v=zasm::call(s,a))return v;if(auto v=zfile::call(s,a))return v;if(auto v=zfile2::builtin(s,a))return v;if(s=="__status"){zcodec::status_line(z5::show(a.at(0)));return z5_nil();}if(s=="key"){return z5::text(zkeys::read_key(0));}
if(s=="waitkey"){std::fflush(stdout);std::string k;while((k=zkeys::read_key(100)).empty()){}return z5::text(k);}
if(s=="__keypressed"){std::string w=z5::show(a.at(0));if(zkeys::first||zkeys::checked.count(w)){zkeys::first=false;zkeys::checked.clear();zkeys::cur=zkeys::read_key(0);}zkeys::checked.insert(w);return z5_bool(zkeys::same(w,zkeys::cur));}
if(s=="__listen"){std::fflush(stdout);zkeys::checked.clear();zkeys::first=false;zkeys::cur=zkeys::read_key(15);if(zkeys::cur=="esc"){zkeys::restore();return z5_bool(0);}return z5_bool(1);}
if(s=="lastkey"){return z5::text(zkeys::cur);}
if(s=="__lib_begin"||s=="__lib_end")return z5_nil();
if(s=="__trust_check"){static std::set<std::string> asked;std::string lib=z5::show(a.at(0)),blocks=a.size()>1?z5::show(a[1]):"";if(asked.count(lib))return z5_nil();
 const char* h=getenv("HOME");std::string tf=std::string(h?h:".")+"/.zl/trust.txt";{std::ifstream f(tf);std::string l;while(std::getline(f,l)){while(!l.empty()&&(l.back()=='\r'||l.back()==' '))l.pop_back();if(l==lib){asked.insert(lib);return z5_nil();}}}
 std::string name=lib.rfind("py:",0)==0?lib.substr(3):lib;std::fflush(stdout);
 FILE* tty=std::fopen("/dev/tty","r+");FILE* o=tty?tty:stderr;
 std::fprintf(o,"the %s library is untrusted do you still want to run it [y/n/t]\ny = yes n = no t = trust(adds the library to the trust list)\nused blocks from the library :\n%s",name.c_str(),blocks.c_str());std::fflush(o);
 if(!tty){std::fprintf(stderr,"[ZL] no terminal to ask, so the %s library was not run\n",name.c_str());std::exit(1);}
 std::string ans;while(true){std::fprintf(tty,"> ");std::fflush(tty);char buf[64];if(!std::fgets(buf,sizeof buf,tty)){ans="n";break;}ans=buf;while(!ans.empty()&&(ans.back()=='\n'||ans.back()=='\r'||ans.back()==' '))ans.pop_back();for(auto& c:ans)c=(char)tolower((unsigned char)c);if(ans=="y"||ans=="n"||ans=="t"||ans=="yes"||ans=="no"||ans=="trust")break;}
 std::fclose(tty);
 if(ans[0]=='n'){std::fprintf(stderr,"[ZL] stopped: the %s library was not run\n",name.c_str());std::exit(1);}
 if(ans[0]=='t'){std::ofstream f(tf,std::ios::app);f<<lib<<"\n";std::fprintf(stderr,"[ZL] %s added to the trust list (%s)\n",name.c_str(),tf.c_str());}
 asked.insert(lib);return z5_nil();}
if(s=="wait"||s=="sleep"){double d=a.empty()?0:(a[0]->k==z5::V::Int?(double)a[0]->i:a[0]->d);if(a.size()>1){auto u=z5::show(a[1]);if(u=="ms")d/=1000;else if(u=="min"||u=="dk")d*=60;}if(d>0){std::fflush(stdout);std::this_thread::sleep_for(std::chrono::microseconds((long long)(d*1e6)));}return z5_nil();}if(s=="__print"){std::cout<<z5::show(a.at(0))<<std::flush;return z5_nil();}if(s=="__get"){auto o=a.at(0);z5::V* d=a.size()>2?a[2]:nullptr;if(!o||o->k!=z5::V::Obj)return d;auto k=z5::show(a.at(1));auto it=o->fields.find(k);return it==o->fields.end()||!it->second||it->second->k==z5::V::Nil?d:(z5::V*)it->second;}if(s=="__lower"){auto t=z5::show(a.at(0));for(auto& c:t)c=(char)std::tolower((unsigned char)c);return z5::text(t);}if(s=="__json_parse"){auto t=z5::show(a.at(0));size_t b=t.find_first_not_of(" \t\r\n");if(b==std::string::npos||(t[b]!='{'&&t[b]!='['&&t[b]!='"'))return z5_nil();try{return zpy::json_parse(t);}catch(...){return z5_nil();}}if(s=="__json_text"){std::string o;zpy::plain_json(o,a.at(0));return z5::text(o);}if(auto v=zmedia::call(s,a))return v;if(auto v=zcodec::call(s,a))return v;

if(s=="int" || s=="int64" ||
   s=="float" || s=="double" ||
   s=="string" || s=="bool") {

    if(a.size()!=1)
        z5::fail("Conversion requires one argument");

    auto v=a[0];

    if(s=="string")
        return z5::text(z5::show(v));

    if(s=="bool")
        return z5_bool(z5::truth(v));

    if((s=="int" || s=="int64") &&
       v->k==Z5V::Int)
        return v;

    double x;

    if(v->k==Z5V::Text) {
        try {
            size_t used=0;
            x=std::stod(v->s,&used);
            if(used!=v->s.size())
                z5::fail("Invalid numeric string");
        } catch(...) {
            z5::fail("Invalid numeric conversion");
        }
    } else {
        x=z5::num(v);
    }

    if(s=="int" || s=="int64") {
        if(!std::isfinite(x) ||
           x < -9223372036854775808.0 ||
           x >= 9223372036854775808.0)
            z5::fail("Integer overflow");

        return z5::integer(
            static_cast<long long>(x)
        );
    }

    if(s=="float")
        return z5::real(
            static_cast<double>(
                static_cast<float>(x)
            )
        );

    return z5::real(x);
}

if(s=="log")
{for(auto v:a)std::cout<<z5::show(v);std::cout<<std::endl;return z5_nil();}if(s=="input"){if(a.size()>1)z5::fail("input accepts one argument");return z5::text(zl_input(a.empty()?"":z5::show(a[0]).c_str()));}if(s=="isanum"||s=="isaletter"){if(a.size()!=1)z5::fail("Expected one argument");auto x=z5::show(a[0]);return z5_bool(s=="isanum"?zl_isnum(x.c_str()):zl_isletter(x.c_str()));}if(s=="startsandbox")return z5::integer(zl_start());if(z5::modules.count(s))return z5::construct(s,args);return z5::invoke(s,nullptr,args);}
namespace zstr {
using namespace z5;
typedef std::u32string U;
static U dec(const std::string& s){U o;size_t i=0,n=s.size();while(i<n){unsigned char c=s[i];char32_t cp;int k;
 if(c<0x80){cp=c;k=1;}else if((c>>5)==6&&i+1<n){cp=((c&31)<<6)|(s[i+1]&63);k=2;}else if((c>>4)==14&&i+2<n){cp=((c&15)<<12)|((s[i+1]&63)<<6)|(s[i+2]&63);k=3;}else if((c>>3)==30&&i+3<n){cp=((c&7)<<18)|((s[i+1]&63)<<12)|((s[i+2]&63)<<6)|(s[i+3]&63);k=4;}else{cp=c;k=1;}
 o.push_back(cp);i+=k;}return o;}
static std::string enc(const U& u){std::string o;for(char32_t c:u){if(c<0x80)o+=(char)c;else if(c<0x800){o+=(char)(0xC0|(c>>6));o+=(char)(0x80|(c&63));}else if(c<0x10000){o+=(char)(0xE0|(c>>12));o+=(char)(0x80|((c>>6)&63));o+=(char)(0x80|(c&63));}else{o+=(char)(0xF0|(c>>18));o+=(char)(0x80|((c>>12)&63));o+=(char)(0x80|((c>>6)&63));o+=(char)(0x80|(c&63));}}return o;}
static std::string enc1(char32_t c){return enc(U(1,c));}
// one letter to upper / lower (Latin, Latin-1, Latin Extended-A, Greek, Cyrillic); tr = Turkish i/I rules
static char32_t up1(char32_t c,bool tr){
 if(c>='a'&&c<='z'){if(tr&&c=='i')return 0x130;return c-32;}
 if(c==0x131)return 'I';
 if(c>=0xE0&&c<=0xFE&&c!=0xF7)return c-32;if(c==0xFF)return 0x178;
 if(c>=0x100&&c<=0x17F&&c!=0x130&&c!=0x131&&c!=0x138&&c!=0x149){bool odd_up=(c>=0x139&&c<=0x148)||(c>=0x179&&c<=0x17E);if(odd_up){if(c%2==0)return c-1;}else if(c%2==1)return c-1;return c;}
 if(c>=0x3B1&&c<=0x3C9&&c!=0x3C2)return c-32;if(c==0x3C2)return 0x3A3;
 if(c>=0x430&&c<=0x44F)return c-32;if(c>=0x450&&c<=0x45F)return c-80;return c;}
static char32_t lo1(char32_t c,bool tr){
 if(c>='A'&&c<='Z'){if(tr&&c=='I')return 0x131;return c+32;}
 if(c==0x130)return 'i';
 if(c>=0xC0&&c<=0xDE&&c!=0xD7)return c+32;if(c==0x178)return 0xFF;
 if(c>=0x100&&c<=0x17F&&c!=0x130&&c!=0x131&&c!=0x138&&c!=0x149){bool odd_up=(c>=0x139&&c<=0x148)||(c>=0x179&&c<=0x17E);if(odd_up){if(c%2==1)return c+1;}else if(c%2==0)return c+1;return c;}
 if(c>=0x391&&c<=0x3A9&&c!=0x3A2)return c+32;
 if(c>=0x410&&c<=0x42F)return c+32;if(c>=0x400&&c<=0x40F)return c+80;return c;}
static bool isup(char32_t c){return lo1(c,true)!=c||c=='I';}
static bool islo(char32_t c){return up1(c,true)!=c||c==0xDF||c==0x131||c=='i';}
static bool isalpha1(char32_t c){return (c<0x80&&isalpha((int)c))||isup(c)||islo(c)||c==0xAA||c==0xBA||(c>=0x5D0&&c<=0x5EA)||(c>=0x620&&c<=0x64A)||(c>=0x671&&c<=0x6D3)||(c>=0x904&&c<=0x939)||(c>=0x3041&&c<=0x30FF)||(c>=0x3400&&c<=0x4DBF)||(c>=0x4E00&&c<=0x9FFF)||(c>=0xAC00&&c<=0xD7A3);}
static bool isdec1(char32_t c){return (c>='0'&&c<='9')||(c>=0x660&&c<=0x669)||(c>=0x6F0&&c<=0x6F9)||(c>=0x966&&c<=0x96F)||(c>=0xFF10&&c<=0xFF19);}
static bool isdig1(char32_t c){return isdec1(c)||c==0xB2||c==0xB3||c==0xB9||(c>=0x2070&&c<=0x2079&&c!=0x2071&&c!=0x2072&&c!=0x2073)||(c>=0x2080&&c<=0x2089)||(c>=0x2460&&c<=0x2468);}
static bool isnum1(char32_t c){return isdig1(c)||(c>=0xBC&&c<=0xBE)||(c>=0x2150&&c<=0x218B)||(c>=0x2160&&c<=0x2188)||c==0x3007||(c>=0x4E00&&(c==0x4E00||c==0x4E8C||c==0x4E09||c==0x56DB||c==0x4E94||c==0x516D||c==0x4E03||c==0x516B||c==0x4E5D||c==0x5341));}
static bool isspace1(char32_t c){return c==' '||(c>=9&&c<=13)||(c>=0x1C&&c<=0x1F)||c==0x85||c==0xA0||c==0x1680||(c>=0x2000&&c<=0x200A)||c==0x2028||c==0x2029||c==0x202F||c==0x205F||c==0x3000;}
static bool isprint1(char32_t c){return !(c<0x20||(c>=0x7F&&c<=0xA0)||c==0xAD||c==0x2028||c==0x2029)||c==' ';}
static bool tr_of(z5::VL& a,size_t i){if(a.size()>i){auto l=show(a[i]);for(auto& ch:l)ch=(char)tolower((unsigned char)ch);return !(l=="en"||l=="english"||l=="c");}return true;}
static U lowerU(const U& u,bool tr){U o;for(char32_t c:u)o.push_back(lo1(c,tr));return o;}
static U upperU(const U& u,bool tr){U o;for(char32_t c:u){if(c==0xDF){o.push_back('S');o.push_back('S');}else o.push_back(up1(c,tr));}return o;}
static long long cpi(V* v){return asint(v);}
static long long norm(long long i,long long n){if(i<0)i+=n;if(i<0)i=0;if(i>n)i=n;return i;}
static V* lst(const std::vector<std::string>& v){auto l=make(V::List);for(auto& x:v)l->a.push_back(text(x));return l;}
static bool given(z5::VL& a,size_t i){return a.size()>i&&a[i]&&a[i]->k!=V::Nil;}
static std::vector<std::string> split_ws(const U& u,long long maxs,bool right){std::vector<U> parts;
 if(!right){size_t i=0,n=u.size();while(i<n){while(i<n&&isspace1(u[i]))i++;if(i>=n)break;if(maxs>=0&&(long long)parts.size()==maxs){size_t e=n;while(e>i&&isspace1(u[e-1]))e--;parts.push_back(u.substr(i,e-i));break;}size_t j=i;while(j<n&&!isspace1(u[j]))j++;parts.push_back(u.substr(i,j-i));i=j;}}
 else{long long i=(long long)u.size();while(i>0){while(i>0&&isspace1(u[i-1]))i--;if(i<=0)break;if(maxs>=0&&(long long)parts.size()==maxs){long long b=0;while(b<i&&isspace1(u[b]))b++;parts.push_back(u.substr(b,i-b));break;}long long j=i;while(j>0&&!isspace1(u[j-1]))j--;parts.push_back(u.substr(j,i-j));i=j;}std::reverse(parts.begin(),parts.end());}
 std::vector<std::string> o;for(auto& p:parts)o.push_back(enc(p));return o;}
static std::vector<std::string> split_sep(const U& u,const U& sep,long long maxs,bool right){if(sep.empty())fail("split: empty separator");std::vector<U> parts;
 if(!right){size_t i=0;while(true){if(maxs>=0&&(long long)parts.size()==maxs){parts.push_back(u.substr(i));break;}size_t j=u.find(sep,i);if(j==U::npos){parts.push_back(u.substr(i));break;}parts.push_back(u.substr(i,j-i));i=j+sep.size();}}
 else{size_t e=u.size();while(true){if(maxs>=0&&(long long)parts.size()==maxs){parts.push_back(u.substr(0,e));break;}if(e<sep.size()){parts.push_back(u.substr(0,e));break;}size_t j=u.rfind(sep,e-sep.size());if(j==U::npos){parts.push_back(u.substr(0,e));break;}parts.push_back(u.substr(j+sep.size(),e-j-sep.size()));e=j;}std::reverse(parts.begin(),parts.end());}
 std::vector<std::string> o;for(auto& p:parts)o.push_back(enc(p));return o;}
static U strip_set(const U& u,const U* chars,int side){auto in=[&](char32_t c){return chars?chars->find(c)!=U::npos:isspace1(c);};size_t b=0,e=u.size();if(side&1)while(b<e&&in(u[b]))b++;if(side&2)while(e>b&&in(u[e-1]))e--;return u.substr(b,e-b);}
static long long find_in(const U& u,const U& sub,z5::VL& a,bool right){long long n=u.size();long long b=given(a,1)?norm(cpi(a[1]),n):0,e=given(a,2)?norm(cpi(a[2]),n):n;if(e<b||(long long)sub.size()>e-b)return -1;U part=u.substr(b,e-b);size_t r=right?part.rfind(sub):part.find(sub);return r==U::npos?-1:(long long)r+b;}
// "{}" "{0}" "{name}" "{:>8}" "{:.2f}" "{:05d}" "{:,}"
static std::string fmt_one(V* v,const std::string& spec){
 char fill=' ',align=0,sign=0,type=0;bool comma=false,zero=false;int width=-1,prec=-1;size_t i=0;std::string sp=spec;
 auto isal=[](char c){return c=='<'||c=='>'||c=='^'||c=='=';};
 if(sp.size()>=2&&isal(sp[1])){fill=sp[0];align=sp[1];i=2;}else if(!sp.empty()&&isal(sp[0])){align=sp[0];i=1;}
 if(i<sp.size()&&(sp[i]=='+'||sp[i]=='-'||sp[i]==' '))sign=sp[i++];
 if(i<sp.size()&&sp[i]=='0'){zero=true;i++;}
 while(i<sp.size()&&isdigit((unsigned char)sp[i])){width=(width<0?0:width)*10+(sp[i]-'0');i++;}
 if(i<sp.size()&&sp[i]==','){comma=true;i++;}
 if(i<sp.size()&&sp[i]=='.'){i++;prec=0;while(i<sp.size()&&isdigit((unsigned char)sp[i])){prec=prec*10+(sp[i]-'0');i++;}}
 if(i<sp.size())type=sp[i];
 std::string body;bool num=v&&(v->k==V::Int||v->k==V::Real);
 if(num&&(type=='f'||type=='F'||type=='e'||type=='E'||type=='%'||type=='g'||(prec>=0&&type==0))){double d=v->k==V::Int?(double)v->i:v->d;if(type=='%')d*=100;char b[128];std::string f="%."+std::to_string(prec<0?6:prec)+(type=='e'||type=='E'?std::string(1,type):type=='g'?"g":"f");snprintf(b,sizeof b,f.c_str(),d);body=b;if(type=='%')body+="%";}
 else if(num&&(type=='x'||type=='X'||type=='o'||type=='b'||type=='d'||type=='c')){long long n=v->k==V::Int?v->i:(long long)v->d;bool neg=n<0;unsigned long long u=neg?-(unsigned long long)n:n;
  if(type=='c')body=enc1((char32_t)n);else{int base=type=='x'||type=='X'?16:type=='o'?8:type=='b'?2:10;if(!u)body="0";while(u){int dgt=u%base;body.insert(body.begin(),(char)(dgt<10?'0'+dgt:(type=='X'?'A':'a')+dgt-10));u/=base;}if(neg)body="-"+body;}}
 else body=show(v);
 if(comma&&num){std::string& b=body;size_t dot=b.find('.');size_t endi=dot==std::string::npos?b.size():dot;size_t st=(b[0]=='-')?1:0;for(long long k=(long long)endi-3;k>(long long)st;k-=3)b.insert((size_t)k,",");}
 if(num&&sign&&body[0]!='-')body=(sign=='+'?"+":sign==' '?" ":"")+body;
 if(!num&&prec>=0){U u=dec(body);if((long long)u.size()>prec)body=enc(u.substr(0,prec));}
 long long len=dec(body).size();
 if(width>len){long long pad=width-len;if(zero&&!align&&num){size_t at=(body[0]=='-'||body[0]=='+'||body[0]==' ')?1:0;body.insert(at,std::string(pad,'0'));}
  else{char a=align?align:(num?'>':'<');std::string f(pad,fill);if(a=='<')body+=f;else if(a=='>')body=f+body;else if(a=='^'){body=std::string(pad/2,fill)+body+std::string(pad-pad/2,fill);}else if(a=='='){size_t at=(body[0]=='-'||body[0]=='+')?1:0;body.insert(at,f);}}}
 return body;}
static V* field_of(V* o,const std::string& k){if(!o||o->k!=V::Obj)return nullptr;auto it=o->fields.find(k);return it==o->fields.end()?nullptr:it->second;}
static std::string format(const std::string& s,z5::VL& pos,V* names){std::string o;size_t i=0;int auto_i=0;
 while(i<s.size()){char c=s[i];if(c=='{'&&i+1<s.size()&&s[i+1]=='{'){o+='{';i+=2;continue;}if(c=='}'&&i+1<s.size()&&s[i+1]=='}'){o+='}';i+=2;continue;}
  if(c=='{'){size_t e=s.find('}',i);if(e==std::string::npos)fail("format: '{' is not closed");std::string in=s.substr(i+1,e-i-1),key=in,spec;size_t colon=in.find(':');if(colon!=std::string::npos){key=in.substr(0,colon);spec=in.substr(colon+1);}
   std::string attr;size_t dot=key.find('.');if(dot!=std::string::npos){attr=key.substr(dot+1);key=key.substr(0,dot);}
   V* v=nullptr;if(key.empty()){if(auto_i>=(int)pos.size())fail("format: not enough values for {}");v=pos[auto_i++];}else if(isdigit((unsigned char)key[0])){size_t k=std::stoul(key);if(k>=pos.size())fail("format: no value {"+key+"}");v=pos[k];}else{v=field_of(names,key);if(!v)fail("format: no value named '"+key+"'");}
   if(!attr.empty()){V* f=field_of(v,attr);if(!f)fail("format: no field '"+attr+"'");v=f;}
   o+=fmt_one(v,spec);i=e+1;continue;}
  o+=c;i++;}return o;}
static U tabs(const U& u,long long ts){U o;long long col=0;for(char32_t c:u){if(c=='\t'){if(ts>0){long long n=ts-(col%ts);o.append(n,' ');col+=n;}}else{o.push_back(c);col=(c=='\n'||c=='\r')?0:col+1;}}return o;}
V* method(V* self,const std::string& m,z5::VL& a){
 const std::string& s=self->s;U u=dec(s);long long n=u.size();
 auto arg=[&](size_t i)->std::string{return show(a.at(i));};
 auto argU=[&](size_t i){return dec(arg(i));};
 if(m=="lower")return text(enc(lowerU(u,tr_of(a,0))));
 if(m=="upper")return text(enc(upperU(u,tr_of(a,0))));
 if(m=="casefold"){U o;for(char32_t c:u){if(c==0xDF){o.push_back('s');o.push_back('s');}else if(c==0x3C2)o.push_back(0x3C3);else if(c==0x130)o.push_back('i');else o.push_back(lo1(c,false));}return text(enc(o));}
 if(m=="capitalize"){bool tr=tr_of(a,0);U o=lowerU(u,tr);if(!o.empty())o[0]=up1(u[0]==0x130?'i':lo1(u[0],tr),tr);return text(enc(o));}
 if(m=="title"){bool tr=tr_of(a,0);U o;bool start=true;for(char32_t c:u){bool al=isalpha1(c);if(al){o.push_back(start?up1(c,tr):lo1(c,tr));start=false;}else{o.push_back(c);start=true;}}return text(enc(o));}
 if(m=="swapcase"){bool tr=tr_of(a,0);U o;for(char32_t c:u){if(c==0xDF){o.push_back('S');o.push_back('S');}else if(isup(c))o.push_back(lo1(c,tr));else if(islo(c))o.push_back(up1(c,tr));else o.push_back(c);}return text(enc(o));}
 if(m=="split"||m=="rsplit"){long long mx=given(a,1)?cpi(a[1]):-1;bool r=m=="rsplit";if(!given(a,0))return lst(split_ws(u,mx,r));return lst(split_sep(u,argU(0),mx,r));}
 if(m=="splitlines"){bool keep=given(a,0)&&z5_truth(a[0]);std::vector<std::string> o;size_t i=0,b=0;auto brk=[](char32_t c){return c=='\n'||c=='\r'||c==0x0B||c==0x0C||c==0x1C||c==0x1D||c==0x1E||c==0x85||c==0x2028||c==0x2029;};
  while(i<u.size()){if(brk(u[i])){size_t e=i+1;if(u[i]=='\r'&&e<u.size()&&u[e]=='\n')e++;o.push_back(enc(u.substr(b,(keep?e:i)-b)));i=b=e;}else i++;}if(b<u.size())o.push_back(enc(u.substr(b)));return lst(o);}
 if(m=="join"){V* l=a.at(0);std::string o;if(l->k==V::List){for(size_t i=0;i<l->a.size();i++){if(i)o+=s;o+=show(l->a[i]);}}else{U x=dec(show(l));for(size_t i=0;i<x.size();i++){if(i)o+=s;o+=enc1(x[i]);}}return text(o);}
 if(m=="partition"||m=="rpartition"){U sep=argU(0);if(sep.empty())fail(m+": empty separator");size_t j=m=="partition"?u.find(sep):u.rfind(sep);auto l=make(V::List);
  if(j==U::npos){if(m=="partition"){l->a={text(s),text(""),text("")};}else{l->a={text(""),text(""),text(s)};}}else l->a={text(enc(u.substr(0,j))),text(enc(sep)),text(enc(u.substr(j+sep.size())))};return l;}
 if(m=="replace"){U o=argU(0),w=argU(1);long long cnt=given(a,2)?cpi(a[2]):-1;U r;size_t i=0;long long done=0;
  if(o.empty()){for(size_t k=0;k<=u.size();k++){if(cnt<0||done<cnt){r+=w;done++;}if(k<u.size())r.push_back(u[k]);}return text(enc(r));}
  while(true){size_t j=(cnt>=0&&done>=cnt)?U::npos:u.find(o,i);if(j==U::npos){r+=u.substr(i);break;}r+=u.substr(i,j-i);r+=w;i=j+o.size();done++;}return text(enc(r));}
 if(m=="find"||m=="rfind")return integer(find_in(u,argU(0),a,m=="rfind"));
 if(m=="index"||m=="rindex"){long long r=find_in(u,argU(0),a,m=="rindex");if(r<0)fail(m+": '"+arg(0)+"' is not in the text (ValueError)");return integer(r);}
 if(m=="count"){U sub=argU(0);long long b=given(a,1)?norm(cpi(a[1]),n):0,e=given(a,2)?norm(cpi(a[2]),n):n;if(e<b)return integer(0);U part=u.substr(b,e-b);if(sub.empty())return integer((long long)part.size()+1);long long c=0;size_t i=0;while((i=part.find(sub,i))!=U::npos){c++;i+=sub.size();}return integer(c);}
 if(m=="strip"||m=="lstrip"||m=="rstrip"){int side=m=="strip"?3:m=="lstrip"?1:2;if(given(a,0)){U ch=argU(0);return text(enc(strip_set(u,&ch,side)));}return text(enc(strip_set(u,nullptr,side)));}
 if(m=="removeprefix"){std::string p=arg(0);return text(s.compare(0,p.size(),p)==0?s.substr(p.size()):s);}
 if(m=="removesuffix"){std::string p=arg(0);return text(!p.empty()&&s.size()>=p.size()&&s.compare(s.size()-p.size(),p.size(),p)==0?s.substr(0,s.size()-p.size()):s);}
 if(m=="startswith"||m=="endswith"){std::vector<std::string> opts;V* x=a.at(0);if(x->k==V::List)for(auto y:x->a)opts.push_back(show(y));else opts.push_back(show(x));
  long long b=given(a,1)?norm(cpi(a[1]),n):0,e=given(a,2)?norm(cpi(a[2]),n):n;U part=e>b?u.substr(b,e-b):U();for(auto& o:opts){U p=dec(o);if(p.size()>part.size())continue;if(m=="startswith"?part.compare(0,p.size(),p)==0:part.compare(part.size()-p.size(),p.size(),p)==0)return z5_bool(1);}return z5_bool(0);}
 auto all=[&](auto f){if(u.empty())return z5_bool(0);for(char32_t c:u)if(!f(c))return z5_bool(0);return z5_bool(1);};
 if(m=="isalpha")return all(isalpha1);
 if(m=="isdigit")return all(isdig1);
 if(m=="isdecimal")return all(isdec1);
 if(m=="isnumeric")return all(isnum1);
 if(m=="isalnum")return all([](char32_t c){return isalpha1(c)||isnum1(c);});
 if(m=="isspace")return all(isspace1);
 if(m=="isascii"){for(char32_t c:u)if(c>0x7F)return z5_bool(0);return z5_bool(1);}
 if(m=="isprintable"){for(char32_t c:u)if(!isprint1(c))return z5_bool(0);return z5_bool(1);}
 if(m=="islower"||m=="isupper"){bool any=false;for(char32_t c:u){bool U_=isup(c),L=islo(c);if(m=="islower"?U_&&!L:L&&!U_)return z5_bool(0);if(m=="islower"?L:U_)any=true;}return z5_bool(any);}
 if(m=="istitle"){bool any=false,prev=false;for(char32_t c:u){bool U_=isup(c)&&!islo(c),L=islo(c)&&!isup(c);if(U_){if(prev)return z5_bool(0);prev=true;any=true;}else if(L){if(!prev)return z5_bool(0);prev=true;}else prev=false;}return z5_bool(any);}
 if(m=="isidentifier"){if(u.empty())return z5_bool(0);for(size_t i=0;i<u.size();i++){char32_t c=u[i];bool ok=c=='_'||isalpha1(c)||(i>0&&isdec1(c));if(!ok)return z5_bool(0);}return z5_bool(1);}
 if(m=="format"){z5::VL pos;auto names=make(V::Obj);names->s="dict";for(auto v:a){if(v&&v->k==V::Obj&&v->s=="__kw")names->fields[show(v->fields["name"])]=v->fields["value"];else pos.push_back(v);}return text(format(s,pos,names));}
 if(m=="format_map"){z5::VL pos;return text(format(s,pos,a.at(0)));}
 if(m=="center"||m=="ljust"||m=="rjust"){long long w=cpi(a.at(0));U fill=given(a,1)?argU(1):U(1,' ');if(fill.size()!=1)fail(m+": the fill must be one character");if(w<=n)return text(s);long long pad=w-n;U o;
  if(m=="ljust")o=u+U(pad,fill[0]);else if(m=="rjust")o=U(pad,fill[0])+u;else{long long left=pad/2+(pad&n&1);o=U(left,fill[0])+u+U(pad-left,fill[0]);}return text(enc(o));}
 if(m=="zfill"){long long w=cpi(a.at(0));if(w<=n)return text(s);U o=u;size_t at=(!u.empty()&&(u[0]=='-'||u[0]=='+'))?1:0;o.insert(at,U(w-n,'0'));return text(enc(o));}
 if(m=="expandtabs")return text(enc(tabs(u,given(a,0)?cpi(a[0]):8)));
 if(m=="encode"){std::string e=given(a,0)?arg(0):"utf-8";for(auto& ch:e)ch=(char)tolower((unsigned char)ch);bool strict=!(given(a,1)&&(arg(1)=="ignore"||arg(1)=="replace"));auto l=make(V::List);
  if(e=="utf-8"||e=="utf8"){for(unsigned char c:s)l->a.push_back(integer(c));return l;}
  long long lim=e=="ascii"||e=="us-ascii"?0x7F:(e=="latin-1"||e=="latin1"||e=="iso-8859-1")?0xFF:-1;
  if(e=="utf-16"||e=="utf-16le"){for(char32_t c:u){auto put=[&](unsigned v){l->a.push_back(integer(v&255));l->a.push_back(integer(v>>8));};if(c>=0x10000){c-=0x10000;put(0xD800+(c>>10));put(0xDC00+(c&1023));}else put(c);}return l;}
  if(lim<0)fail("encode: unknown encoding "+e+" (utf-8, utf-16, ascii, latin-1)");
  for(char32_t c:u){if((long long)c>lim){if(strict)fail("encode: '"+enc1(c)+"' cannot be written in "+e);if(given(a,1)&&arg(1)=="replace")l->a.push_back(integer('?'));continue;}l->a.push_back(integer(c));}return l;}
 if(m=="maketrans"){auto d=make(V::Obj);d->s="dict";if(a.size()==1&&a[0]->k==V::Obj){for(auto& kv:a[0]->fields)d->fields[kv.first]=kv.second;return d;}U x=argU(0),y=given(a,1)?argU(1):U();if(x.size()!=y.size())fail("maketrans: the first two texts must have the same length");
  for(size_t i=0;i<x.size();i++)d->fields[enc1(x[i])]=text(enc1(y[i]));if(given(a,2))for(char32_t c:argU(2))d->fields[enc1(c)]=z5_nil();return d;}
 if(m=="translate"){V* t=a.at(0);std::string o;for(char32_t c:u){std::string k=enc1(c);V* r=field_of(t,k);if(!r){r=field_of(t,std::to_string((long long)c));}if(!r){o+=k;continue;}if(r->k==V::Nil)continue;if(r->k==V::Int)o+=enc1((char32_t)r->i);else o+=show(r);}return text(o);}
 if(m=="len"||m=="length")return integer(n);
 return nullptr;}
}

extern "C" Z5V* z5_method(Z5V*v,const char*n,Z5V*args){std::string s=n;auto&a=args->a;if(v->k==Z5V::Namespace&&v->s=="py")return zpy::ns_method(s,a);if(is_py(v))return zpy::method(v,s,a);if(v->k==Z5V::Text){if(auto r=zstr::method(v,s,a))return r;}no_kwargs(a,s);if(v->k==Z5V::Namespace&&v->s=="f")return zfile2::ns_method(s,a);if(v->k==Z5V::Obj&&v->fields.count("__fid"))return zfile2::obj_method(v,s,a);if(getenv("ZL_TRACE_CALL"))std::cerr<<"ZL dispatch: ["<<s<<"]\n";if(v->k==Z5V::Obj){auto fi=v->fields.find(s);if(fi!=v->fields.end()&&fi->second&&((fi->second->k==Z5V::Obj&&fi->second->s=="__fn")||is_py(fi->second)))return z5_callvalue(fi->second,args);return z5::invoke(v->s+"."+s,v,args);}if(v->k==Z5V::List&&s=="add"&&a.size()==1)return z5_append(v,a[0]);if(v->k==Z5V::List){auto eq=[](Z5V* x,Z5V* y){if(x==y)return true;if(!x||!y)return false;if((x->k==Z5V::Int||x->k==Z5V::Real)&&(y->k==Z5V::Int||y->k==Z5V::Real))return z5::num(x)==z5::num(y);if(x->k==Z5V::Text&&y->k==Z5V::Text)return x->s==y->s;if(x->k==Z5V::Nil&&y->k==Z5V::Nil)return true;return false;};auto& L=v->a;
 if(s=="count"&&a.size()==1){long long n=0;for(auto& x:L)if(eq(x,a[0]))n++;return z5::integer(n);}
 if((s=="index"||s=="find")&&a.size()==1){for(size_t i=0;i<L.size();i++)if(eq(L[i],a[0]))return z5::integer((long long)i);if(s=="find")return z5::integer(-1);z5::fail("index: the value is not in the list");}
 if(s=="contains"&&a.size()==1){for(auto& x:L)if(eq(x,a[0]))return z5_bool(1);return z5_bool(0);}
 if(s=="remove"&&a.size()==1){for(size_t i=0;i<L.size();i++)if(eq(L[i],a[0])){L.erase(L.begin()+i);return z5_nil();}z5::fail("remove: the value is not in the list");}
 if(s=="pop"){if(L.empty())z5::fail("pop: the list is empty");long long i=a.empty()?(long long)L.size()-1:z5::asint(a[0]);if(i<0)i+=L.size();if(i<0||i>=(long long)L.size())z5::fail("pop: index out of range");Z5V* r=L[i];z5::Ref keep(r);L.erase(L.begin()+i);z5::ref_inc(r);z5::ref_dec(r);return r;}
 if(s=="insert"&&a.size()==2){long long i=z5::asint(a[0]);if(i<0)i+=L.size();if(i<0)i=0;if(i>(long long)L.size())i=L.size();L.insert(L.begin()+i,z5::Ref(a[1]));return z5_nil();}
 if(s=="clear"&&a.empty()){L.clear();return z5_nil();}
 if(s=="reverse"&&a.empty()){std::reverse(L.begin(),L.end());return z5_nil();}
 if(s=="extend"&&a.size()==1&&a[0]->k==Z5V::List){z5::VL c=a[0]->a;for(auto& x:c)L.push_back(x);return z5_nil();}
 if(s=="copy"&&a.empty()){auto l=z5::make(Z5V::List);l->a=L;return l;}
 if(s=="sort"&&a.size()<=1){bool rev=!a.empty()&&z5_truth(a[0]);std::stable_sort(L.begin(),L.end(),[&](const z5::Ref& x,const z5::Ref& y){bool lt;if(x->k==Z5V::Text&&y->k==Z5V::Text)lt=x->s<y->s;else lt=z5::num(x)<z5::num(y);if(rev){if(x->k==Z5V::Text&&y->k==Z5V::Text)return y->s<x->s;return z5::num(y)<z5::num(x);}return lt;});return z5_nil();}
}
if(v->k==Z5V::List&&s=="size"&&a.empty())return z5::integer(v->a.size());if(s=="available"&&a.empty()){if(v->k==Z5V::Int)return z5_bool(zl_compute_available(v->i));if(v->s=="gpu")return z5_bool(zl_compute_available(4));}if(v->s=="system"&&s=="exec"&&a.size()>=1&&a.size()<=3)return z5::text(zl_exec(z5::show(a[0]).c_str(),a.size()>1?z5_truth(a[1]):1,a.size()>2?z5::show(a[2]).c_str():"UTF-8"));if(v->s=="sandbox"&&s=="exec"&&a.size()==2)return z5::text(zl_sandbox(z5::show(a[0]).c_str(),z5::show(a[1]).c_str()));if(v->s=="native"){if(a.size()>3)z5::fail("Native supports up to three integer arguments");auto f=dlsym(RTLD_DEFAULT,s.c_str());if(!f)z5::fail("Native symbol unavailable: "+s);long long x[3]={};for(size_t i=0;i<a.size();i++)x[i]=z5::asint(a[i]);return z5::integer(reinterpret_cast<long long(*)(long long,long long,long long)>(f)(x[0],x[1],x[2]));}z5::fail("Unknown method: "+s);}

// arguments for native C calls: ints as they are, text as a C string, arrays as a pointer to their items
extern "C" long long z5_asnative(Z5V*v){if(!v||v->k==Z5V::Nil)return 0;if(v->k==Z5V::Int)return v->i;if(v->k==Z5V::Text)return (long long)v->s.c_str();if(v->k==Z5V::Arr)return (long long)(((long long*)v->i)+2);
 if(v->k==Z5V::Real)z5::fail("native calls take int, text or arrays; use int(...) for floats");z5::fail("native calls take int, text or arrays, got "+z5::type_name(v));}
extern "C" long long z5_asint(Z5V*v){if(!v||v->k!=Z5V::Int)z5::fail("type error: expected int, got "+z5::type_name(v));return v->i;}
extern "C" long long z5_asfloat(Z5V*v){if(!v||(v->k!=Z5V::Int&&v->k!=Z5V::Real))z5::fail("type error: expected float, got "+z5::type_name(v));double d=z5::num(v);long long b;memcpy(&b,&d,8);return b;}
extern "C" Z5V* z5_fromfloat(long long b){double d;memcpy(&d,&b,8);return z5::real(d);}
extern "C" void z5_trap_overflow(){z5::fail("integer overflow");}
extern "C" void z5_trap_div(){z5::fail("division by zero");}
extern "C" Z5V* z5_fromint(long long i){return z5::integer(i);}
extern "C" void z5_checkargs(Z5V*v,long long n){if(v->a.size()>(unsigned long long)n)z5::fail("Too many arguments");}

