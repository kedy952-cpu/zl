const w=process.argv[2];
function fib(n){return n<2?n:fib(n-1)+fib(n-2)}
if(w=="fib")console.log(fib(32));
if(w=="loop"){let s=0;for(let i=0;i<1e8;i++)s+=i%7;console.log(s)}
if(w=="mandel"){let n=1000,c=0;for(let y=0;y<n;y++)for(let x=0;x<n;x++){let cr=x*3/n-2,ci=y*2/n-1,zr=0,zi=0,k=0;while(k<50&&zr*zr+zi*zi<4){let t=zr*zr-zi*zi+cr;zi=2*zr*zi+ci;zr=t;k++}if(k==50)c++}console.log(c)}
if(w=="array"){let n=1e7,a=new Float64Array(n);for(let i=0;i<n;i++)a[i]=i*.5;let s=0;for(let i=0;i<n;i++)s+=a[i];console.log(s)}
if(w=="list"){let l=[];for(let i=0;i<1e6;i++)l.push(i);console.log(l.length)}
if(w=="text"){let s="";for(let i=0;i<2e5;i++)s+="a";console.log(s.length)}
