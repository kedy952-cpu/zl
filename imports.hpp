// Source packages: one .zl file per package; dependencies expanded once.
#include "internal_libs.hpp"
// filled while imports are expanded: Python names the program may use, and C / C++ to link
vector<string> zl_extra_globals,zl_link_sources;string zl_link_flags,zl_compile_flags;
// ---- trust list (~/.zl/trust.txt): libraries not on it can only be used inside unsafe { } ----
map<string,string> zl_name_lib;      // name the program can use -> untrusted library it comes from
map<string,string> zl_def_lib;       // function / module defined by a library -> library
set<string> zl_untrusted_c;          // untrusted c: / cpp: libraries (used through native.*)
fs::path zl_trust_file(){const char*h=getenv("HOME");return fs::path(h?h:".")/".zl/trust.txt";}
set<string> zl_trust_list(){set<string> t;auto p=zl_trust_file();
 if(!fs::exists(p)){fs::create_directories(p.parent_path());{ofstream f(p);f<<"# ZL trust list: one library per line (zl trust <name> / zl untrust <name>)\n";
  // libraries that were installed before the trust list existed are trusted once, so nothing breaks
  const char*h=getenv("HOME");fs::path libs=fs::path(h?h:".")/".zl/libs";if(fs::is_directory(libs))for(auto& e:fs::directory_iterator(libs))if(e.path().extension()==".zl")f<<e.path().stem().string()<<"\n";}}
 ifstream f(p);string l;while(getline(f,l)){auto b=l.find_first_not_of(" \t\r");if(b==string::npos||l[b]=='#')continue;auto e=l.find_last_not_of(" \t\r");t.insert(l.substr(b,e-b+1));}return t;}
bool zl_trusted(const string& key){static set<string> t=zl_trust_list();return t.count(key)>0;}
// remembers what an untrusted ZL library defines and marks its code with __lib_begin / __lib_end
string zl_mark_library(const string& lib,const string& text){bool trusted=zl_trusted(lib);istringstream in(text);string l;smatch m;
 while(getline(in,l)){if(regex_search(l,m,regex(R"(^module\s+([A-Za-z_]\w*))"))||regex_search(l,m,regex(R"(^(?:[A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*\()"))||regex_search(l,m,regex(R"(^_struct\s+([A-Za-z_]\w*))"))){string n=m[1];if(n=="if"||n=="while"||n=="for")continue;zl_def_lib[n]=lib;if(!trusted)zl_name_lib[n]=lib;}}
 if(trusted)return text;return "__lib_begin(\""+lib+"\")\n"+text+"\n__lib_end()\n";}
string zl_capture(const string& c){string o;FILE* p=popen(c.c_str(),"r");if(!p)return o;char b[4096];size_t r;while((r=fread(b,1,sizeof b,p)))o.append(b,r);pclose(p);while(!o.empty()&&(o.back()=='\n'||o.back()==' '))o.pop_back();return o;}
// #import { py:numpy }  #import { py:numpy=np }  #import { c:sqlite3 }  #import { cpp:wrapper.cpp }
bool import_external(const string& n,const fs::path& dir,string& out){
 if(n.rfind("py:",0)==0){string spec=n.substr(3),mod=spec,alias;auto eq=spec.find('=');if(eq!=string::npos){mod=spec.substr(0,eq);alias=spec.substr(eq+1);}
  if(!regex_match(mod,regex("[A-Za-z_][A-Za-z0-9_.]*")))throw runtime_error("Invalid Python module: "+mod);
  if(alias.empty())alias=mod.substr(mod.rfind('.')+1);
  if(!regex_match(alias,regex("[A-Za-z_][A-Za-z0-9_]*")))throw runtime_error("Invalid name for Python module: "+alias);
  zl_extra_globals.push_back(alias);if(!zl_trusted("py:"+mod))zl_name_lib[alias]="py:"+mod;out+="py.import(\""+mod+"\", \""+alias+"\")\n";return true;}
 if(n.rfind("c:",0)==0||n.rfind("cpp:",0)==0){string spec=n.substr(n.find(':')+1);if(!zl_trusted(n))zl_untrusted_c.insert(n);
  if(regex_match(spec,regex(".*\\.(c|cc|cpp|cxx|mm)"))){auto src=dir/spec;if(!fs::is_regular_file(src))throw runtime_error("C/C++ source not found: "+src.string());
   auto c=fs::canonical(src).string();if(find(zl_link_sources.begin(),zl_link_sources.end(),c)==zl_link_sources.end())zl_link_sources.push_back(c);return true;}
  if(!regex_match(spec,regex("[A-Za-z0-9_+.-]+")))throw runtime_error("Invalid library name: "+spec);
  if(zl_capture("pkg-config --exists "+q(spec)+" 2>/dev/null && echo yes")=="yes"){zl_link_flags+=" "+zl_capture("pkg-config --libs "+q(spec));zl_compile_flags+=" "+zl_capture("pkg-config --cflags "+q(spec));}
  else zl_link_flags+=" -l"+spec;
  return true;}
 return false;}
fs::path library_dir(){const char* p=getenv("ZL_LIB_DIR");if(p)return p;const char*h=getenv("HOME");if(!h)throw runtime_error("HOME is missing");return fs::path(h)/".zl/libs";}
fs::path install_library(string name){if(!regex_match(name,regex("[A-Za-z_][A-Za-z0-9_-]*")))throw runtime_error("Invalid library name");if(internal_libraries().count(name))throw runtime_error("'"+name+"' is built into ZL; just write #import { "+name+" }");auto dest=library_dir()/(name+".zl");if(fs::is_regular_file(dest))return dest;const char* repo=getenv("ZL_REPOSITORY");if(repo&&string(repo).rfind("file://",0)==0){auto base=fs::path(string(repo).substr(7));auto src=base/(name+".zl");if(!fs::is_regular_file(src))src=base/(name+".z");if(!fs::is_regular_file(src))throw runtime_error("Local library not found: "+name);fs::create_directories(dest.parent_path());fs::copy_file(src,dest);return dest;}if(!repo||string(repo).rfind("https://",0)!=0)throw runtime_error("Set ZL_REPOSITORY to an HTTPS source repository URL");fs::create_directories(dest.parent_path());auto tmp=dest.string()+".download";if(fs::exists(tmp))throw runtime_error("Download already exists");string url=string(repo)+"/"+name+".zl";if(cmd("curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' -o "+q(tmp)+" "+q(url))){fs::remove(tmp);throw runtime_error("Download failed: "+name);}fs::rename(tmp,dest);return dest;}
// an internal library may #import other internal libraries (yt uses url)
string expand_internal(const string& n,set<fs::path>&seen){istringstream in(internal_libraries().at(n));string l,out;smatch m;while(getline(in,l)){if(regex_match(l,m,regex(R"(^\s*#import\s*\{([^}]+)\}\s*;?\s*(?://.*)?$)"))){string names=m[1];for(char&c:names)if(c==',')c=' ';istringstream ns(names);string d;while(ns>>d)if(internal_libraries().count(d)&&seen.insert(fs::path("/<zl-internal>")/d).second)out+=expand_internal(d,seen);continue;}out+=l+"\n";}return out;}
string expand_source(fs::path p,set<fs::path>&seen,set<fs::path>&active){p=fs::canonical(p);if(active.count(p))throw runtime_error("Circular import: "+p.string());if(!seen.insert(p).second)return "";active.insert(p);istringstream in(read(p));string l,out;smatch m;while(getline(in,l)){if(trim(l).rfind("#import",0)==0 && l.find('}')==string::npos){string more;while(getline(in,more)){l+=" "+more;if(more.find('}')!=string::npos)break;}}if(regex_match(l,m,regex(R"(^\s*#import\s*\{([^}]+)\}\s*;?\s*(?://.*)?$)"))){string names=m[1];for(char&c:names)if(c==',')c=' ';istringstream ns(names);string n;while(ns>>n){if(import_external(n,p.parent_path(),out))continue;if(!regex_match(n,regex("[A-Za-z_][A-Za-z0-9_-]*")))throw runtime_error("Invalid import: "+n);auto dep=p.parent_path()/(n+".zl");if(!fs::is_regular_file(dep))dep=p.parent_path()/(n+".z");if(!fs::is_regular_file(dep)&&internal_libraries().count(n)){if(seen.insert(fs::path("/<zl-internal>")/n).second)out+=expand_internal(n,seen);continue;}if(!fs::is_regular_file(dep)){const char* repo=getenv("ZL_REPOSITORY");if(repo&&string(repo).rfind("file://",0)==0){auto root=fs::path(string(repo).substr(7));dep=root/(n+".zl");if(!fs::is_regular_file(dep))dep=root/(n+".z");}if(!fs::is_regular_file(dep))dep=install_library(n);out+=zl_mark_library(n,expand_source(dep,seen,active));continue;}out+=expand_source(dep,seen,active);}}else out+=l+"\n";}active.erase(p);return out;}
// qml { ... } blocks: the QML inside is kept as text and run by Qt's qml runtime
// (ZL values go in with {{name}}). Line numbers stay the same.
string qml_blocks(const string& s){string o;size_t i=0,n=s.size();auto word=[&](size_t k){return k<n&&(isalnum((unsigned char)s[k])||s[k]=='_');};
 while(i<n){char c=s[i];
  if(c=='/'&&i+1<n&&s[i+1]=='/'){size_t e=s.find('\n',i);if(e==string::npos)e=n;o+=s.substr(i,e-i);i=e;continue;}
  if(c=='/'&&i+1<n&&s[i+1]=='*'){size_t e=s.find("*/",i+2);e=e==string::npos?n:e+2;o+=s.substr(i,e-i);i=e;continue;}
  if(c=='"'||c=='\''){size_t e=i+1;while(e<n&&s[e]!=c){if(s[e]=='\\')e++;e++;}e=min(n,e+1);o+=s.substr(i,e-i);i=e;continue;}
  // keypressed("a") { ... }  ->  if (__keypressed("a")) { ... }      listen { ... } -> while (__listen()) { ... }
  if(c=='k'&&s.compare(i,10,"keypressed")==0&&!(i>0&&(word(i-1)||s[i-1]=='.'))&&!word(i+10)){size_t k=i+10;while(k<n&&(s[k]==' '||s[k]=='\t'))k++;
   if(k<n&&s[k]=='('){size_t e=k+1;int d=1;while(e<n&&d){if(s[e]=='"'||s[e]=='\''){char qc=s[e];e++;while(e<n&&s[e]!=qc){if(s[e]=='\\')e++;e++;}}else if(s[e]=='(')d++;else if(s[e]==')')d--;e++;}
    size_t z=e;while(z<n&&(s[z]==' '||s[z]=='\t'))z++;if(z<n&&s[z]=='{'){string arg=s.substr(k+1,e-k-2);if(arg.find_first_not_of(" \t")==string::npos)arg="\"any\"";o+="if (__keypressed("+arg+")) ";i=z;continue;}}}
  if(c=='l'&&s.compare(i,6,"listen")==0&&!(i>0&&(word(i-1)||s[i-1]=='.'))&&!word(i+6)){size_t k=i+6;while(k<n&&(s[k]==' '||s[k]=='\t'))k++;if(k<n&&s[k]=='{'){o+="while (__listen()) ";i=k;continue;}}
  bool zgq=i>=10&&s.compare(i-10,10,"zgraphics.")==0&&!(i>10&&(word(i-11)||s[i-11]=='.'));
  if(c=='q'&&s.compare(i,3,"qml")==0&&(zgq||!(i>0&&(word(i-1)||s[i-1]=='.')))&&!word(i+3)){size_t k=i+3;while(k<n&&(s[k]==' '||s[k]=='\t'))k++;
   if(k<n&&s[k]=='{'){if(zgq)o.resize(o.size()-10);size_t b=k+1,e=b;int d=1;while(e<n&&d){char x=s[e];
     if(x=='/'&&e+1<n&&s[e+1]=='/'){while(e<n&&s[e]!='\n')e++;continue;}
     if(x=='/'&&e+1<n&&s[e+1]=='*'){size_t z=s.find("*/",e+2);e=z==string::npos?n:z+2;continue;}
     if(x=='"'||x=='\''||x=='`'){size_t z=e+1;while(z<n&&s[z]!=x){if(s[z]=='\\')z++;z++;}e=z+1;continue;}
     if(x=='{')d++;if(x=='}')d--;e++;}
    if(d)throw runtime_error("qml { ... } block is not closed");string body=s.substr(b,e-1-b),lit;int lines=0;
    for(size_t z=0;z<body.size();z++){char x=body[z];
     if(x=='{'&&z+1<body.size()&&body[z+1]=='{'){size_t q=body.find("}}",z+2);if(q!=string::npos&&body.substr(z+2,q-z-2).find('\n')==string::npos){lit+="\" + string("+body.substr(z+2,q-z-2)+") + \"";z=q+1;continue;}}
     if(x=='\n'){lit+="\\n";lines++;}else if(x=='\\')lit+="\\\\";else if(x=='"')lit+="\\\"";else if(x=='\r'){}else if(x=='\t')lit+="\\t";else lit+=x;}
    o+="__qml_run(\""+lit+"\")"+string(lines,'\n');i=e;continue;}}
  o+=c;i++;}
 return o;}
string expand_source(fs::path p){set<fs::path>s,a;return qml_blocks(expand_source(p,s,a));}
