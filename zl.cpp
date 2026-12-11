#include <algorithm>
#include <cstring>
#include <iostream>
#include <vector>
#include <cctype>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <regex>
#include <map>
#include <set>
#include <chrono>
#include <cstdlib>
#include <sys/wait.h>
using namespace std; namespace fs=std::filesystem;
string trim(string s){auto i=s.find_first_not_of(" \t\r\n;");return i==string::npos?"":s.substr(i,s.find_last_not_of(" \t\r\n;")-i+1);}
string read(fs::path p){ifstream f(p);if(!f)throw runtime_error("Cannot read "+p.string());return {istreambuf_iterator<char>(f),{}};}
string q(string s){string r="'";for(char c:s)r+=c=='\''?"'\\''":string(1,c);return r+"'";}
int cmd(string s){int r=system(s.c_str());return r==-1?1:WIFEXITED(r)?WEXITSTATUS(r):128+WTERMSIG(r);}
// the machine and OS the program is made for (the computer zl runs on, unless --target is given)
struct ZlTarget{bool arm;std::string os;};
inline ZlTarget& zl_target(){static ZlTarget t{
#if defined(__aarch64__) || defined(_M_ARM64)
 true,
#else
 false,
#endif
#if defined(__APPLE__)
 "mac"
#elif defined(_WIN32)
 "windows"
#else
 "linux"
#endif
};static bool once=false;if(!once){once=true;if(const char* e=getenv("ZL_TARGET")){std::string v=e;t.arm=v.find("arm")!=std::string::npos||v.find("aarch64")!=std::string::npos;if(v.find("mac")!=std::string::npos||v.find("darwin")!=std::string::npos)t.os="mac";else if(v.find("win")!=std::string::npos)t.os="windows";else if(v.find("linux")!=std::string::npos)t.os="linux";}}return t;}
#include "imports.hpp"
#include "zpm.hpp"
#include "kernel.hpp"
#include "host5.hpp"
int foreign_asm(vector<string> a){if(a.size()!=3)throw runtime_error("Usage: zl foreign-asm source output.s");auto src=fs::canonical(a[1]);auto out=fs::absolute(a[2]);if(src==out)throw runtime_error("Output equals source");string ext=src.extension().string(),cc,flags;if(ext==".c"){cc="cc";flags=" -S -O2 ";}else if(ext==".cpp"||ext==".cc"||ext==".cxx"){cc="c++";flags=" -S -O2 ";}else if(ext==".rs"){cc="rustc";flags=" --crate-type=lib --emit=asm -C opt-level=2 ";}else throw runtime_error("Supported: C, C++, Rust");return cmd(q(cc)+flags+q(src.string())+" -o "+q(out.string()));}
 string foreign_links(){string flags;const char* env=getenv("ZL_LINK_ASM");if(env){istringstream in(env);string path;while(getline(in,path,':')){auto p=fs::canonical(path);if(p.extension()!=".s"&&p.extension()!=".S")throw runtime_error("Expected assembly file");flags+=" "+q(p.string());}}return flags;}
 int main(int argc,char**argv){try{vector<string>a(argv+1,argv+argc);if(!a.empty()&&a[0]=="foreign-asm")return foreign_asm(a);if(int r=zpm(a);r>=0)return r;if(a.empty()||a[0]=="--help"){cout<<"zl compile [-r] source target [args...]\nzl emit-asm source target\nzl run source [args...]\nzl install library | py:package | cpp:package | github:user/repo\nzl uninstall / update / info <same>\nzl list\nzl trust [library]   zl untrust library\nzl kernel [-r] source target\nzl expand source target\n";return 0;}if(a[0]=="kernel"||(a[0]=="compile"&&a.size()>=4&&a.back()=="--freestanding"))return kernel_command(a);if(!a.empty()&&(a[0]=="trust"||a[0]=="untrust")){auto tf=zl_trust_file();zl_trust_list();
  if(a.size()==1){ifstream f(tf);string l;cout<<"trusted libraries ("<<tf.string()<<"):\n";while(getline(f,l))if(!l.empty()&&l[0]!='#')cout<<"  "<<l<<"\n";return 0;}
  vector<string> lines;{ifstream f(tf);string l;while(getline(f,l))lines.push_back(l);}
  for(size_t i=1;i<a.size();i++){string n=a[i];auto it=find(lines.begin(),lines.end(),n);if(a[0]=="trust"){if(it==lines.end())lines.push_back(n);cout<<"trusted: "<<n<<"\n";}else{if(it!=lines.end())lines.erase(it);cout<<"untrusted: "<<n<<"\n";}}
  ofstream f(tf);for(auto& l:lines)f<<l<<"\n";return 0;}
 if(a.size()==2&&a[0]=="install"){cout<<install_library(a[1])<<'\n';return 0;}if(a.size()==3&&a[0]=="expand"){auto source=expand_source(a[1]);ofstream f(a[2]);f<<source;if(!f)throw runtime_error("Cannot write expanded source");return 0;}bool run=false,temp=false,assembly=false;fs::path src,out;string extra;if(a[0]=="compile"&&(a.size()==3||(a.size()>=4&&a[1]=="-r"))){run=a[1]=="-r";src=a[run?2:1];out=a[run?3:2];if(run)for(size_t i=4;i<a.size();i++)extra+=" "+q(a[i]);}else if(a[0]=="emit-asm"&&a.size()==3){assembly=true;src=a[1];out=a[2];}else if(a.size()==1||(a.size()>=2&&a[0]=="run")){run=temp=true;src=a.size()==1?a[0]:a[1];for(size_t i=2;i<a.size();i++)extra+=" "+q(a[i]);out=fs::temp_directory_path()/("zl-"+to_string(chrono::steady_clock::now().time_since_epoch().count()));}else throw runtime_error("Invalid arguments");if(src.extension().empty())src.replace_extension(".zl");src=fs::canonical(src);out=fs::absolute(out);if(fs::is_directory(out))out/=src.stem();if(fs::exists(out)&&fs::equivalent(src,out))throw runtime_error("Target is source");string generated;{H5 g;g.loadfile(src);generated=g.finish();}fs::create_directories(out.parent_path());auto asmfile=assembly?out:fs::path(out.string()+".zl.s");if(!assembly&&fs::exists(asmfile))throw runtime_error("Temporary assembly path exists");{ofstream f(asmfile);f<<generated;if(!f)throw runtime_error("Cannot write assembly");}if(assembly)return 0;const char* cc=getenv("CXX");string runtime=getenv("ZL_RUNTIME")?getenv("ZL_RUNTIME"):(fs::path(getenv("HOME"))/".zl/runtime.cpp").string();string compiler=q(cc?cc:"c++");
 // the runtime is compiled once and cached next to it (runtime.cpp.o); rebuilt only when runtime.cpp changes
 string object=runtime+".o";int r=0;
 if(!fs::exists(object)||fs::last_write_time(object)<fs::last_write_time(runtime)){cerr<<"ZL: calisma ortami derleniyor (sadece ilk seferde, 30 sn kadar surebilir)...\n";string tmpobj=object+".tmp"+to_string(chrono::steady_clock::now().time_since_epoch().count());r=cmd(compiler+" -std=c++17 -O2 -c "+q(runtime)+" -o "+q(tmpobj));if(r){fs::remove(tmpobj);fs::remove(asmfile);return r;}fs::rename(tmpobj,object);}
 // C / C++ from #import { c:... } / { cpp:file.cpp }; Homebrew folders on Mac
 string ext;for(auto& src:zl_link_sources)ext+=" "+q(src);
 string dirs;for(auto d:{"/opt/homebrew","/usr/local"})if(fs::is_directory(string(d)+"/lib")){dirs+=string(" -L")+d+"/lib";if(!zl_link_sources.empty())dirs+=string(" -I")+d+"/include";}
 if(!zl_link_sources.empty())ext=" -std=c++17 -O2"+zl_compile_flags+ext;
 r=cmd(compiler+" "+q(asmfile.string())+foreign_links()+ext+" "+q(object)+dirs+zl_link_flags+(getenv("ZL_LDFLAGS")?string(" ")+getenv("ZL_LDFLAGS"):string(""))+" -o "+q(out.string()));fs::remove(asmfile);if(!r&&run)r=cmd(q(out.string())+extra);if(temp)fs::remove(out);return r;}catch(exception&e){cerr<<"zl: "<<e.what()<<'\n';return 1;}}
