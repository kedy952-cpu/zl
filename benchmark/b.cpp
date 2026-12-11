#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
long long fib(long long n){return n<2?n:fib(n-1)+fib(n-2);}
int main(int c,char**v){const char*w=v[1];
 if(!strcmp(w,"fib"))printf("%lld\n",fib(32));
 if(!strcmp(w,"loop")){long long s=0;for(long long i=0;i<100000000;i++)s+=i%7;printf("%lld\n",s);}
 if(!strcmp(w,"mandel")){int n=1000,cnt=0;for(int y=0;y<n;y++)for(int x=0;x<n;x++){double cr=x*3.0/n-2,ci=y*2.0/n-1,zr=0,zi=0;int k=0;while(k<50&&zr*zr+zi*zi<4){double t=zr*zr-zi*zi+cr;zi=2*zr*zi+ci;zr=t;k++;}if(k==50)cnt++;}printf("%d\n",cnt);}
 if(!strcmp(w,"array")){int n=10000000;std::vector<double>a(n);for(int i=0;i<n;i++)a[i]=i*0.5;double s=0;for(int i=0;i<n;i++)s+=a[i];printf("%f\n",s);}
 if(!strcmp(w,"list")){std::vector<long long>l;for(int i=0;i<1000000;i++)l.push_back(i);printf("%zu\n",l.size());}
 if(!strcmp(w,"text")){std::string s;for(int i=0;i<200000;i++)s+="a";printf("%zu\n",s.size());}}
