import sys
def fib(n): return n if n<2 else fib(n-1)+fib(n-2)
def toplam(n):
    s=0
    for i in range(n): s+=i%7
    return s
def mandel(w):
    c=0
    for y in range(w):
        for x in range(w):
            cr=x*3.0/w-2.0; ci=y*2.0/w-1.0; zr=zi=0.0; k=0
            while k<50 and zr*zr+zi*zi<4.0:
                zr,zi=zr*zr-zi*zi+cr,2.0*zr*zi+ci; k+=1
            if k==50: c+=1
    return c
def dizi(n):
    a=[0.0]*n
    for i in range(n): a[i]=i*0.5
    s=0.0
    for i in range(n): s+=a[i]
    return s
w=sys.argv[1]
if w=="fib":print(fib(32))
if w=="loop":print(toplam(100000000))
if w=="mandel":print(mandel(1000))
if w=="array":print(dizi(10000000))
if w=="list":
    l=[]
    for i in range(1000000): l.append(i)
    print(len(l))
if w=="text":
    s=""
    for i in range(200000): s+="a"
    print(len(s))
