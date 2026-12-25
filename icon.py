import math,struct,zlib
N=192;out=bytearray()
def cl(x): return max(0,min(255,int(x*255)))
for j in range(N):
    out.append(0)
    for i in range(N):
        x=(i+.5)/N*2-1;y=1-(j+.5)/N*2;r=math.hypot(x,y);A=max(0,min(1,(0.985-r)*60))
        c=[.03+.05*(1-r),.03+.03*(1-r),.10+.12*(1-r)]
        for R,k in ((.62,(.3,.95,1)),(.84,(1,.4,.75))):
            g=math.exp(-abs(math.hypot(x,y*1.0)-R)*34)*(.35+.65*max(0,math.sin(math.atan2(y,x)*1.0+R*4)))
            c=[a+b*g for a,b in zip(c,k)]
        q=r/.44
        if q<1:
            z=math.sqrt(1-q*q);f=1-z;nx,ny=x/.44,y/.44
            ir=[.5+.5*math.cos(6.283*(f*1.1+.55+ny*.2+o)) for o in (0,.33,.67)]
            s=max(0,-.42*nx+.62*ny+.66*z)**60
            b=[.25+.3*(ny*.5+.5)]*3
            k=(.45,.75,1)
            e=min(1,(1-q)*18);col=[k[t]*b[t]+ir[t]*f**1.3*1.1+s+.25*max(0,ny)**4 for t in range(3)]
            c=[c[t]*(1-e)+col[t]*e for t in range(3)]
        else: c=[a+b*math.exp(-(q-1)*4)*.5 for a,b in zip(c,(.4,.7,1))]
        out+=bytes([cl(c[0]),cl(c[1]),cl(c[2]),cl(A)])
def ch(t,d): return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
open('res/drawable-xhdpi/icon.png','wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>2I5B',N,N,8,6,0,0,0))+ch(b'IDAT',zlib.compress(bytes(out),9))+ch(b'IEND',b''))
