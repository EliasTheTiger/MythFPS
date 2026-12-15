"""Пепел Олимпа • original procedural static props. Python 3.13, numpy, Pillow.
Run py -3.13 -B make_meshes.py from anywhere. No engine or Blender required.
"""
import sys, math, collections, itertools
from pathlib import Path
ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/'.deps'))
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from math import sin,cos,pi,sqrt
V=np.array
X,Y,Z=np.eye(3)
tau=2*pi
def unit(a):
    return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-14)
def angles(n,phase=0): return np.arange(n)*tau/n+phase
def frame(axis):
    a=unit(V(axis,float))
    u=unit(np.cross(np.eye(3)[np.argmin(abs(a))],a))
    return u,np.cross(a,u)
def ring(o,u,v,r,n=16,phase=0):
    t=angles(n,phase)
    return o+np.outer(np.cos(t),u)*r+np.outer(np.sin(t),v)*r
def geo(p,f):
    a,b,c=p[f].transpose(1,0,2)
    cross=np.cross(b-a,c-a)
    return unit(cross),np.linalg.norm(cross,axis=1),np.sum(a*cross)/6
class Mesh:
    def __init__(self):
        self.parts=[]
    def add(self,p,f,mat):
        p=np.asarray(p,float).reshape(-1,3)
        f=np.asarray(f,int)
        if geo(p,f)[2]<0: f=f[:,::-1]
        self.parts.append((p,f,mat))
    def pts(self): return np.vstack([p for p,_,_ in self.parts])
    def fit(self,bounds):
        p=self.pts()
        for i,b in enumerate(bounds):
            if b is None: continue
            lo,hi=p[:,i].min(),p[:,i].max()
            for q,_,_ in self.parts: q[:,i]=b[0]+(q[:,i]-lo)*(b[1]-b[0])/(hi-lo)
    def save(self,name):
        with (ROOT/(name+'.obj')).open('w',encoding='ascii',newline='\n') as out:
            out.write('# Ash of Olympus | centimetres | +X forward +Y right +Z up | box UV 32 cm\n')
            off=co=0
            for number,(p,f,mat) in enumerate(self.parts):
                p=p.round(7)
                n,ar,vol=geo(p,f)
                assert vol>0 and ar.min()>1e-9,(name,number,mat,vol,ar.min())
                ns=smooth(p,f,n)
                uv=boxuv(p,f,n)
                out.write('g %s_%03d\n'%(mat,number))
                out.writelines('v %.7f %.7f %.7f\n'%tuple(q) for q in p)
                out.writelines('vt %.9f %.9f\n'%tuple(t) for t in uv)
                out.writelines('vn %.8f %.8f %.8f\n'%tuple(t) for t in ns)
                for tri in f+off+1:
                    out.write('f '+' '.join(f'{k}/{co+j}/{co+j}' for j,k in enumerate(tri,1))+'\n')
                    co+=3
                off+=len(p)
        print(name,sum(len(f) for _,f,_ in self.parts),flush=True)
def boxuv(p,f,n):
    k=np.argmax(abs(n),axis=1)
    i,j=(k+1)%3,(k+2)%3
    a=np.arange(len(f))[:,None]
    return np.stack((p[f,i[:,None]]*np.sign(n[a,k[:,None]]),p[f,j[:,None]]),axis=-1).reshape(-1,2)/32
def smooth(p,f,n):
    # Join only fans connected across soft edges. Corner angles weight normals.
    roots=list(range(f.size))
    def root(i):
        while roots[i]!=i:
            roots[i]=roots[roots[i]]
            i=roots[i]
        return i
    edges={}
    for i,tri in enumerate(f):
        for j,a in enumerate(tri):
            b=tri[(j+1)%3]
            s,t=3*i+j,3*i+(j+1)%3
            if (b,a) in edges:
                u,v=edges.pop((b,a))
                if n[i]@n[u//3]>0.7660444431:
                    roots[root(s)]=root(v)
                    roots[root(t)]=root(u)
            else:
                assert (a,b) not in edges
                edges[a,b]=s,t
    assert not edges
    q=p[f]
    l=unit(np.roll(q,1,1)-q)
    r=unit(np.roll(q,-1,1)-q)
    w=np.arccos(np.clip((l*r).sum(2),-1,1))
    idx=[root(i) for i in range(f.size)]
    acc=np.zeros((f.size,3))
    np.add.at(acc,idx,(n[:,None,:]*w[:,:,None]).reshape(-1,3))
    return unit(acc[idx])
def quad(f,a,b,c,d):
    f.extend([(a,b,c),(a,c,d)])
def loft(rows,mat='bronze',loop=False):
    rows=np.asarray(rows,float)
    m,n=rows.shape[:2]
    p=list(rows.reshape(-1,3))
    f=[]
    for i in range(m if loop else m-1):
        for j in range(n):
            k=(j+1)%n
            a=i*n
            b=((i+1)%m)*n
            quad(f,a+j,a+k,b+k,b+j)
    if not loop:
        for i in (0,m-1):
            c=len(p)
            p.append(rows[i].mean(0))
            for j in range(n):
                a,b=i*n+j,i*n+(j+1)%n
                f.append((b,a,c) if i==0 else (a,b,c))
    M.add(p,f,mat)
def turn(o,axis,profile,mat='bronze',n=16,loop=False,phase=0):
    u,v=frame(axis)
    loft([ring(V(o)+axis*z,u,v,r,n,phase) for z,r in profile],mat,loop)
def disc(o,a,r,h,mat='bronze',n=16,b=None):
    b=min(h*.24,r*.16) if b is None else b
    turn(o,a,[(-h/2,r-b),(-h/2+b,r),(h/2-b,r),(h/2,r-b)],mat,n)
def band(o,a,r,h,t,mat='gold',n=20):
    k=h/2
    b=min(k*.42,t*.35)
    turn(o,a,[(-k,r-t),(-k,r-b),(b-k,r),(k-b,r),(k,r-b),(k,r-t)],mat,n,True)
def stud(o,a,r=.5,mat='gold',n=8):
    turn(o,unit(a),[(-.40*r,.94*r),(.12*r,r),(.48*r,.73*r),(.64*r,.38*r)],mat,n)
def sweep(points,r,mat='bronze',n=10,bevel=True,shape=1):
    p=V(points,float)
    radii=np.broadcast_to(r,(len(p),))
    tang=unit(np.diff(p,axis=0))
    tang=unit(np.vstack([tang[0],tang[:-1]+tang[1:],tang[-1]]))
    u,_=frame(tang[0])
    rows=[]
    for i,(o,a,s) in enumerate(zip(p,tang,radii)):
        u=unit(u-a*(u@a))
        v=np.cross(a,u)*shape
        if bevel and i in (0,len(p)-1):
            d=(1 if i==0 else -1)*min(s*.18,np.linalg.norm(p[i]-p[1 if i==0 else -2])*.27)
            cap=ring(o,u,v,s*.82,n)
            rim=ring(o+a*d,u,v,s,n)
            rows.extend([cap,rim] if i==0 else [rim,cap])
        else: rows.append(ring(o,u,v,s,n))
    loft(rows,mat)
def polygon(poly,axis,c,h,b=.15,mat='bronze'):
    # Extrude a convex silhouette with an inset along each face normal.
    q=V(poly,float)
    e=unit(np.roll(q,-1,axis=0)-q)
    norm=np.column_stack([-e[:,1],e[:,0]])
    if np.sum((q-q.mean(0))*norm)>0: norm=-norm
    d=norm+np.roll(norm,1,axis=0)
    d/=np.sum(d*norm,axis=1,keepdims=True)
    b=min(h*.28,b)
    rows=[]
    for z,be in [(-h/2,b),(-h/2+b,0),(h/2-b,0),(h/2,b)]:
        rows.append(np.insert(q+d*be,axis,c+z,axis=1))
    loft(rows,mat)
def slab(o,size,mat='bronze',b=.12,cut=.24,axis=2):
    i,j=[k for k in range(3) if k!=axis]
    x,y=size[i]/2,size[j]/2
    k=min(cut,x*.55,y*.55)
    q=V([(-x+k,-y),(x-k,-y),(x,-y+k),(x,y-k),(x-k,y),(-x+k,y),(-x,y-k),(-x,-y+k)])
    polygon(q+V([o[i],o[j]]),axis,o[axis],size[axis],min(b,k*.64),mat)
def grid(us,vs,fn,mat,skip=lambda i,j:False,wrap=False):
    # Two continuous skins joined at perimeter and all cutouts.
    p=[]; f=[]; idx={}; edges={}
    def point(i,j,s):
        key=(i%len(us),j,s)
        if key not in idx:
            idx[key]=len(p)
            p.append(fn(us[key[0]],vs[j],s))
        return idx[key]
    for i in range(len(us)-1+int(wrap)):
        for j in range(len(vs)-1):
            if skip(i,j): continue
            corners=[(i,j),(i+1,j),(i+1,j+1),(i,j+1)]
            a,b=[[point(k,l,s) for k,l in corners] for s in (0,1)]
            quad(f,*a)
            quad(f,*b[::-1])
            for k in range(4):
                x,y=a[k-1],a[k]
                if (y,x) in edges: del edges[y,x]
                else: edges[x,y]=(y,x,b[k-1],b[k])
    for rim in edges.values(): quad(f,*rim)
    M.add(p,f,mat)
def curve(a,b,c,count=9):
    return [(1-t)**2*V(a)+2*t*(1-t)*V(b)+t*t*V(c) for t in np.linspace(0,1,count)]


def horn(side):
    t=angles(28)
    rows=[]
    def direction(s):
        a=2.55*s**1.15
        b=.38+.66*s
        return V([-sin(a)*cos(b),side*sin(a)*sin(b),cos(a)])
    def center(s):
        return 45*s*np.mean([direction(x) for x in (np.arange(100)+.5)*s/100],0)
    samples=[(0,1),(.009,1.022),(.028,1.025),(.04,.987)]
    for s in [.07,.163,.251,.334,.413,.488,.56,.63,.697,.76,.82,.875,.925]:
        samples.extend([(s-.015,.986),(s,1.058),(s+.008,1.045),(s+.016,1)])
    samples += [(.959,1),(.979,.98),(.993,1),(1,.92)]
    u=X.copy()
    for s,k in samples:
        a=direction(s)
        u=unit(u-a*(u@a))
        v=np.cross(a,u)*side
        radius=5*k*(1-.885*s)**1.11*(1+s*(1-s)*.4)
        scale=1+min(s*16,1)*(.033*np.sin(7*t+3*s)+.018*np.sin(11*t-4*s)+.03*np.cos(3*t))
        p=center(s)+(np.outer(np.cos(t),u)+np.outer(np.sin(t),v))*(radius*scale[:,None])
        if s>.99: p+=np.outer((.33*np.sin(3*t)+.21*np.sin(7*t)+.35*np.cos(t))*(s-.99)*100,a)
        rows.append(p)
    loft(rows,'horn')
def spike():
    t=angles(24)
    rows=[]
    for z,b in [(0,1),(.5,1.04),(1.6,1.01)]+[(s+d,k) for s in [3,7,10.8,14.4,17.8,21,24,26.8] for d,k in [(-.7,.98),(.32,1.1),(.75,1.01),(1,.95)]]+[(29,.98),(30,.52)]:
        r=4*(1-.986*z/30)**.81*b
        k=np.sin(t*6+z*.12)
        teeth=np.maximum(0,k)**3*min(1,z/3,(30-z)/4)
        ridge=b==1.1
        radius=r*(1+teeth*(.32 if ridge else .07))
        rows.append(np.column_stack([radius*np.cos(t),radius*np.sin(t),z+teeth*(.65 if ridge else 0)]))
    loft(rows,'horn')
def cluster():
    for i,(l,r,tilt) in enumerate([(35,4.1,.07),(21,2.7,.6),(14,2.9,.8),(27,3.55,.47),(10,2.3,.99),(23,3.35,.72),(17,3.1,.57),(8,2.2,1.04),(29,3.2,.37)]):
        a=i*pi/4+.14
        d=X*cos(a)+Y*sin(a)
        o=d*(8.9 if i else 0)
        axis=Z*cos(tilt)+d*sin(tilt)
        u=unit(np.cross(Z,d)); v=np.cross(axis,u)
        q=angles(6,i*.41)
        corners=np.outer(np.cos(q),u)+np.outer(np.sin(q),v)
        facets=np.stack([corners*.955+np.roll(corners,k,axis=0)*.045 for k in (1,-1)],1).reshape(12,3)
        rows=[]
        for h,w in [(0,.75),(.07,.96),(.28,1),(.74,.97),(.79,.92),(.96,.24),(1,.035)]:
            p=o+h*l*axis+r*w*facets
            if h<.74: p[:,2]=h*l*axis[2]+(p[:,2]-h*l*axis[2])*(h/.74)
            if h>.8: p+=.16*r*u
            rows.append(p)
        loft(rows,'ichor')
    turn([0,0,0],Z,[(0,10.7),(.6,12.4),(1.3,12),(2.3,8.5)],'ichor',12)
def pauldron():
    for k in range(3):
        def surface(u,v,s=0):
            a=(-.89+k*.64)+.86*v
            w=(15-.8*k)*(1-.18*abs(a)**2)
            z=16.7*cos(a)-.7*k-6.2*u*u+.94*max(0,(v-.88)/.12)**2
            y=14*sin(a)+1.4*k-1.6*u*u
            return V([u*w,y,z-s*1.04])
        us=np.linspace(-1,1,17)
        grid(us,[0,.06,.24,.46,.66,.82,.88,.95,1],surface,'bronze' if k!=1 else 'rust')
        for v,r in [(.99,.44),(.84,.16)]:
            sweep([surface(u,v) for u in us],r,'gold',8)
        for side in (-1,1):
            sweep([surface(side,v) for v in np.linspace(0,1,10)],.31,'gold',8)
            for u in [.51,.86]:
                stud(surface(side*u,.705),V([u*side,.5*k,1]),.62)
    M.fit([(-15,15),(-14,14),(0,18)])
def helm():
    ang=np.r_[-pi,np.linspace(-2.83,-.32,9),-.158,-.047,.047,.158,np.linspace(.32,2.83,9)]
    zz=[0,.55,2,4,8,11.4,12.3,16,21,25.8,26.6,28,30,31,32]
    def shell(a,z,s=0):
        k=np.interp(z,[0,2,8,17,25,28,31,32],[.80,.84,1,1,.92,.82,.55,.27])
        return V([(15*k-s*1.25)*cos(a)-max(z-12,0)*.18,(13.8*k-1.2*s)*sin(a),z])
    grid(ang,zz,shell,'bronze',lambda i,j: abs(ang[i]+.047)<.001 and 12.3<=zz[j]<25.8,True)
    disc([-3.6,0,31.8],Z,4.2,1,'rust',12)
    # Lens seat. Centre of the 8 cm clear aperture is (15,0,8).
    o=15*X+8*Z
    turn(o,X,[(-3.2,4),(-3.2,4.7),(-1,5.25),(.42,5.25),(1.08,4.76),(1.08,4.25),(.78,4)],'gold',24,True)
    disc(o-X*.16,X,4,.43,'dark',24)
    for a in angles(8,pi/8): stud(o+1.06*X+4.54*(Y*cos(a)+Z*sin(a)),X,.27,'rust')
    for s in [-1,1]:
        sweep([shell(s*.089,z) for z in [12.4,16,21,25,26.4]], [.44,.38,.38,.29,.12],'gold',8)
        for a in [.55,1.81]:
            sweep([shell(s*a,z) for z in [1,2,8,17,25,28,31]],[.17,.37,.45,.4,.48,.37,.12],'gold',8)
        q=13.45*s*Y+14*Z-1.5*X
        disc(q,s*Y,3.75,1.1,'rust',12)
        band(q+.52*s*Y,Y,3.39,.7,.62,'gold',12)
        stud(q+.55*s*Y,s*Y,1.53,'gold',8)
    for s in (-1,1):
        for off in (0,1.21):
            p=[shell(s*a,z+off) for a,z in [(.14,21),(.28,21.9),(.46,22.3),(.72,22.23),(.96,21.45),(1.2,19.5),(1.46,17.1)]]
            sweep(p,[.16,.41,.58,.61,.58,.41,.19] if off==0 else [.1,.18,.24,.25,.24,.17,.1],'gold' if off==0 else 'rust',8)
    for z,r in [(.72,11.75),(2.25,12.15)]:
        turn([0,0,z],Z,[(-.64,r-.7),(-.38,r+.2),(.27,r+.3),(.64,r-.15),(.64,r-1.4),(-.64,r-1.4)],'gold',20,True)
    polygon([(-16,26),(-20,36.8),(-17,38),(1,36.8),(9,29),(6,26)],1,0,2.3,.37,'rust')
    polygon([(-20.2,36.4),(-17.2,38),(1.3,36.8),(4,34.2),(-17,35.6)],1,0,2.85,.21,'gold')
    for s in (-1,1):
        for x in [-14,-9,-4,1]: stud([x,s*1.15,33],s*Y,.47)
    # Keep lens circular. Compress only the side bosses and the surrounding shell.
    side_scale=14/abs(M.pts()[:,1]).max()
    for i,(p,_,_) in enumerate(M.parts):
        if not 2<=i<=11: p[:,1]*=side_scale
    polygon([(9,12.5),(13.28,12.5),(10.05,26.6),(8.2,26.6)],1,0,2.77,.12,'dark')
def mask():
    ys=sorted(set([-10,-9.6,-8,-7.2,0,7.2,8,9.6,10]+[s*(i*1.65+d) for i in range(4) for s in [-1,1] for d in (.5,1.38)]))
    zs=[-10,-9.5,-8,-7.04,-6.14,-5.18,-4.28,-3.32,-2.42,-1.46,0,2.05,3.45,4,6,8.8,9.6,10]
    def plate(y,z,s=0):
        w=1-.18*max(0,-z/10)**1.35-.055*(z/10)**4
        return V([8.55-4.9*(y/10)**2-1.45*(z/10)**2-s*.95,y*w,z*(1-.11*(y/10)**6)])
    def holes(i,j):
        a=abs((ys[i]+ys[i+1])*.5)
        return (j==11 and a<7.2) or (j in (2,4,6,8) and a<6.45 and .49<a%1.65<1.39)
    grid(ys,zs,plate,'rust',holes)
    for z,r in [(3.94,.5),(1.74,.22),(9.85,.34),(-9.85,.32)]:
        sweep([plate(y,z) for y in np.linspace(-9.9,9.9,17)],r,'bronze',8)
    for s in [-1,1]:
        sweep([plate(s*9.85,z) for z in np.linspace(-9.85,9.85,12)],.32,'bronze',8)
        for z in [-7,-2,2.7,7.25]: stud(plate(s*8.46,z),X+s*.85*Y,.56)
        for z in [-4.6,5.1]:
            polygon([(0,s*10),(.1,s*11.7),(1,s*12),(4.1,s*10.15),(4,s*8.55)],2,z,2.45,.17,'leather')
            slab([1.66,s*11.03,z],[1.08,1.95,2.96],'bronze',.12,.28)
            stud([2.22,s*11.08,z],X,.36)
    M.fit([(0,9),(-12,12),(-10,10)])
def spine():
    def skin(u,v,s=0):
        return V([-(1-u*u)*1.32-(1-v*v)*.64-1.62*(1-s),u*(10-2*v*v-1.25*v),v*(15-3.1*u*u)])
    grid(np.linspace(-1,1,17),np.linspace(-1,1,15),skin,'bronze')
    for s in [-1,1]:
        sweep([skin(s,v) for v in np.linspace(-1,1,14)],.42,'gold',8)
        for z in [-.79,-.23,.32,.82]: stud(skin(s*.86,z),-X,.58)
    for v in [-.64,0,.61]:
        o=skin(0,v)
        disc(o,X,2.83,1.14,'rust',10)
        band(o-X*.55,X,2.48,.67,.67,'gold',10)
        sweep([o-X*.47,o-X*2.7+Z*.38,o-X*5+Z*1.46,o-X*(8.8-abs(v)*2)+Z*4.9],[1.96,1.84,1.27,.09],'horn',10)
        for s in [-1,1]:
            sweep([skin(u*s,v+.19*u) for u in np.linspace(.18,.93,6)],[.6,.59,.56,.48,.37,.17],'gold',7)
    M.fit([(-12,0),(-10,10),(-15,15)])
    inner=max(q[0] for q in M.parts[0][0] if np.linalg.norm(q[1:])<1e-5)
    for p,_,_ in M.parts: p[:,0]-=inner


def boiler():
    profile=[(-21,6),(-20.7,7.85),(-19.55,9.58),(-18.05,10.6),(-16.5,11),(16.5,11),(18.05,10.6),(19.55,9.58),(20.7,7.85),(21,6)]
    turn(Z*0,Z,profile,'rust',28)
    for z in [-14,0,14]:
        band(Z*z,Z,11.67,2.18,.92,'bronze',24)
        for t in angles(10):
            a=cos(t)*X+sin(t)*Y
            stud(11.57*a+z*Z,a,.43,'gold',6)
    for s in (-1,1):
        p=s*4.55*Y+20.55*Z
        disc(p,Z,2.6,1.66,'bronze',10)
        disc(p+1.88*Z,Z,1.08,3.54,'gold',8)
        p=p+Z*3.48
        band(p,Z,3.24,.91,.77,'red',12)
        for a in [X,Y]: sweep([p-2.7*a,p+2.7*a],.29,'red',6,False)
        stud(p,Z,.95,'bronze',6)
    path=[[-8,4,16],[-8,11,16]]+curve([-8,11,16],[-8,15.2,16],[-8,15.2,12],6)[1:]+[[-8,15.2,-7]]+curve([-8,15.2,-7],[-8,15.2,-11],[-8,11,-11],6)[1:]+[[-8,4,-11]]
    sweep(path,1.08,'gold',10)
    for z in (16,-11): disc([-8,8.35,z],Y,1.93,2.58,'bronze',8)
    for z in (9,-4): disc([-8,15.2,z],Z,1.39,.97,'bronze',10)
    p=-X*12+Z*7.1
    disc(p,-X,4.62,4.45,'bronze',20)
    band(p-X*2.35,X,4.49,1.09,.73,'gold',20)
    disc(p-X*2.28,X,3.83,.24,'ivory',20)
    for a in np.linspace(-2.2,2.2,11):
        d=Z*cos(a)+Y*sin(a)
        sweep([p-X*2.45+d*2.68,p-X*2.45+d*3.36],.105,'dark',5,False)
    sweep([p-X*2.56-Y*.65-Z*.68,p-X*2.56+Y*1.83+Z*2.12],[.3,.069],'red',6,False)
    stud(p-X*2.49,-X,.47,'dark',8)
def basalt():
    # Clipped Voronoi cells share fracture lines with a small open seam.
    rng=np.random.default_rng(814)
    sites=V([(-12,-7),(-5,-10),(3,-12),(11,-8),(15,0),(-13,2),(-5,-2),(4,-4),(8,4),(-4,6),(-12,10),(0,14),(10,11),(1,2)])
    outline=V([[18*cos(t),16*sin(t)] for t in angles(13,.13)])
    for i,site in enumerate(sites):
        q=outline
        for other in sites:
            if np.array_equal(site,other):continue
            w=(q-(site+other)/2)@(other-site)
            nxt=[]
            for j,b in enumerate(q):
                a=q[j-1]; l,r=w[j-1],w[j]
                if (l<0)!=(r<0):nxt.append(a+l/(l-r)*(b-a))
                if r<=0:nxt.append(b)
            q=V(nxt)
        c=q.mean(0)
        q=np.stack([q*.84+np.roll(q,k,axis=0)*.16 for k in (1,-1)],axis=1).reshape(-1,2)
        h=26-.038*(c@c)+rng.uniform(-3,1)
        tilt=rng.uniform(-.45,.45,2)
        chip=rng.uniform(.52,1,len(q))
        rows=[]
        for z,r in [(0,.72),(.09,.95),(.41,.961),(.76,.966),(.91,.935),(1,.92)]:
            k=(r-(1-chip)*(.6 if z==1 else .09))
            xy=c+(q-c)*k[:,None]
            xy=xy*(.92+.08*z)+V([2.35*z,-1.7*z])
            height=h*z+z*((q-c)@tilt)+((chip-1)*3 if z==.91 else 0)
            rows.append(np.column_stack([xy,height]))
        loft(rows,['basalt','stone','coal'][i%3])
    turn(Z*0,Z,[(0,10),(.82,13.4),(4,12.4),(7,8)],'coal',13)
    M.fit([(-18,18),(-16,16),(0,26)])
def face():
    # A pear-shaped return at x=0 and a continuous scalloped front.
    def surface(u,v,s=0):
        width=10.4*cos(v)*(1+.44*sin(v))
        y=width*sin(u)
        z=14*sin(v)
        x=24.6*cos(u)*cos(v)*(1-.18*sin(v))
        channel=sum(math.exp(-((abs(u)-k*pi/52)/.065)**2) for k in (4,8,12))
        if not s:
            x-=1.22*channel*cos(v)**2*(.64+.36*cos(2*v+.47))
        return V([x,y,z])*(1-.116*s)
    grid(np.linspace(-pi/2,pi/2,53),np.linspace(-1.532,1.532,21),surface,'ivory')
    p=[]; r=[]
    for a in np.linspace(-1.45,1.45,37):
        u=abs(a)/1.45
        v=.125+.235*sin(u*pi)-.051*u
        p.append(surface(a,v)-X*.18)
        r.append(.12+(1-u**2)*(.61+1.02*sin(pi*u)))
    sweep(p,r,'bronze',10,False)
    for s in (-1,1):
        p=[surface(s*1.548,a) for a in np.linspace(-1.531,1.531,21)]
        sweep(p,.45,'gold',8)
    M.fit([(0,25),(-11.5,11.5),(-14,14)])
# Stylised static props only. All ornamental parts are solid.
def arm():
    polygon([(-21,-.3),(-17,2.4),(17,2.4),(24,1),(24,-.8),(19,-1.9),(-16,-1.9)],1,0,5.6,.38,'wood')
    slab([1,0,2.2],[42,4.55,.93],'bronze',.21,.85)
    for s in (-1,1):
        sweep([[-18,s*1.78,2.63],[16,s*1.78,2.63],[21,s*1.78,2.15]],.26,'gold',8)
        limb=curve([17,s*1.22,1],[22,s*8,1.3],[6,s*17.4,2.77],15)
        sweep(limb,np.linspace(1.42,.58,15),'bronze',10,True,.69)
        sweep([p+Z*.73 for p in limb],np.linspace(.35,.14,15),'gold',7)
        sweep([limb[-1],V([-10,0,3.35])],.128,'leather',8,False)
        stud(limb[-1],Z,.68)
        for x in (-15,-10,2,9,16): stud([x,s*2.78,.2],s*Y,.51)
    for x in (-11,6):
        band([x,0,-6.8],X,6.09,4.05,.81,'leather',20)
        for a in [-1,1]:
            band([x+1.54*a,0,-6.8],X,6.31,.66,.54,'bronze',20)
            slab([x,5.97*a,-6.8],[3.32,1.12,2.36],'bronze')
            stud([x,6.59*a,-6.8],a*Y,.64)
    slab([16,0,2.99],[6.88,6.35,1.48],'bronze',.24,.91)
    disc([16,0,3.77],Z,2.07,.6,'gold',12)
    stud([16,0,4],Z,.95,'rust')
    slab([-10.2,0,3.28],[3.85,4,1.18],'rust')
    sweep([[-11,2,3.4],[-14,4.5,2],[-16,4.9,-1.64],[-15,4.9,-3.3]],[.78,.65,.52,.33],'gold',8)
    disc([-13,3.05,.73],Y,1.42,1.12,'bronze',12)
    M.fit([(-21,24),None,None])
    for p,_,_ in M.parts: p[:,0]+=2.5; p[:,2]+=6.8
def drum(profile,mat,n=24,loop=False):
    # Clip the circular silhouette at the hand envelope, with a flat crown.
    rows=[]
    for y,r in profile:
        a=angles(n)
        rows.append(np.column_stack([4+r*np.cos(a),np.full(n,y),2+np.minimum(3.88,r*np.sin(a))]))
    loft(rows,mat,loop)
def sling_metal():
    polygon([(-26,-1.24),(-22,2.52),(-8,4.89),(12,4.89),(16,1.7),(12,-2.83),(-22,-2.83)],1,0,5.58,.38,'bronze')
    slab([18.95,0,1.21],[22.1,5.86,5.13],'rust',.46,.95)
    slab([27.5,0,1.49],[4.94,7.27,6.48],'bronze',.27,.68,0)
    disc([29.96,0,1.46],X,2.65,.08,'dark',12)
    band([29.6,0,1.46],X,2.87,.79,.43,'gold',12)
    slab([-23.2,0,-.96],[7.6,6.46,4.49],'bronze',.46,.9)
    slab([-17,0,-4.88],[8.2,5.64,1.24],'gold',.21,.71)
    for s in (-1,1):
        # Arcs stop short of the crown so that the annular walls never collapse.
        o=V([4,3.97*s,2])
        for r,z in [(4.69,.36),(4.06,.22)]:
            alpha=math.asin((3.93-z)/r)
            p=[o+r*(X*cos(a)+Z*sin(a)) for a in np.linspace(pi-alpha,tau+alpha,25)]
            sweep(p,z,'gold' if r>4.5 else 'bronze',8)
        disc([4,s*4.02,2],Y,2.06,.76,'bronze',14)
        stud([4,s*4.31,2],s*Y,.28,'gold')
        for x,z in [(14,1.73),(22,1.73),(-7,1.21)]:
            disc([x,s*3.23,z],Y,2.05,1.11,'dark',14)
            band([x,s*3.83,z],Y,1.91,.54,.39,'gold',12)
            stud([x,s*3.84,z],s*Y,.84,'bronze')
        sweep([[-14,s*3.41,1.23],[-11,s*3.85,3.57],[-6,s*3.9,5.24],[-3.4,s*3.9,5.22]],[.68,.54,.49,.59],'gold',8)
        for x in [-24,-21,-14,-10,11,25.9]: stud([x,s*3.1,-.69],s*Y,.49)
    slab([4,0,5.76],[7,7.94,.48],'bronze',.1,.42)
def sling_wood():
    polygon([(-21,-4.74),(-19.1,1.72),(-13.95,1.27),(-12.98,-4.74)],1,0,6.24,.41,'wood')
    for s in (-1,1):
        polygon([(-25,-1.03),(-21,1.77),(-10,3.21),(-9,-1.02),(-12,-1.89),(-23,-1.89)],1,s*2.94,.83,.17,'wood')
        for z in [.02,3.47]:
            slab([18,s*3.11,z],[11.3,.86,.54],'leather',.08,.16)
        for x in [-19.5,-18,-16.5,-15]:
            sweep([[x,s*3.15,-4.47],[x+.61,s*3.15,-2.02]],[.26,.31],'leather',8)
        for z in [1.71,2.49]:
            sweep([[-20,s*3.23,z-.81],[-10,s*3.23,z+.34]],.15,'wood',8)
    for x in [-25,-23.5,-22]: slab([x,0,-3.13],[1.23,5.75,.71],'leather')
def sling_glow():
    drum([(-3.94,4.69),(-3.65,5),(-2.01,5),(2.01,5),(3.65,5),(3.94,4.69)],'ichor',32)
    for s in [-1,1]:
        band([4,4.15*s,2],Y,1.67,.65,.41,'ichor',16)
        for a in angles(5):
            d=X*cos(a)+Z*sin(a)
            sweep([V([4,s*3.95,2])+2.24*d,V([4,s*3.95,2])+3.59*d],[.19,.084],'ichor',6,False)
def gastro_wood():
    polygon([(-35,-1.55),(-31,2.71),(-13,3.42),(32,3.34),(38,1.84),(38,-.71),(31,-1.96),(-29,-2.83)],1,0,5.62,.39,'wood')
    polygon([(-21,-3.94),(-20,1),(-13.8,.24),(-13,-3.94)],1,0,6.12,.23,'wood')
    for s in [-1,1]:
        for z in (-1.11,.22,1.51):
            sweep([[-29,s*2.74,z],[-15,s*2.86,z+.2],[17,s*2.86,z+.32],[33,s*2.74,z+.37]],[.11,.17,.17,.1],'wood',8)
        for x in np.linspace(-19.87,-14.5,6):
            sweep([[x,3.02*s,-3.59],[x+.53,3.02*s,-.91]],.29,'leather',8)
    slab([-33.4,0,-.61],[3.2,6.95,6.76],'leather',.31,.74,0)
def gastro_metal():
    for s in [-1,1]:
        p=curve([24,s*1.61,1.1],[31,s*15,1.31],[9,s*26.26,3.7],21)
        sweep(p,np.linspace(1.87,.56,21),'bronze',10,True,.79)
        sweep([q+Z*(1.34-.82*i/20) for i,q in enumerate(p)],np.linspace(.44,.16,21),'gold',8)
        for i in [3,9,15,20]:
            stud(p[i]+Z*(1.23-.74*i/20),Z,.69 if i!=20 else .61,'gold')
        sweep([p[-1],V([-14,0,4.48])],.14,'leather',8,False)
        sweep([[-29,s*1.92,2.82],[-12,s*1.92,3.69],[29,s*1.92,3.62],[37.6,s*1.92,2.01]],.34,'gold',8)
        for x in [-30,-24,-12,1,13,22,32]:
            stud([x,2.79*s,.75],Y*s,.67,'gold')
    slab([1,0,3.43],[38,2.11,.83],'rust',.15,.42)
    for x in np.linspace(-16,18,18):
        polygon([(x-.7,3.7),(x-.37,4.74),(x+.46,4.74),(x+.78,3.7)],1,0,1.91,.11,'gold')
    for x in [-30,-22,-12,20,26,34]:
        z=-.21 if x<0 else .44
        slab([x,0,z],[1.75,6.92,6.43],'bronze',.21,.48,0)
    slab([-17,0,-3.65],[8.55,6.73,.7],'bronze',.11,.31)
    slab([23.5,0,3.67],[8.65,6.92,1.74],'bronze',.34,.73)
    disc([23.5,0,4.6],Z,2.68,.8,'gold',14)
    disc([-33.4,0,.32],Z,1.54,5.83,'gold',12)
    slab([37,0,.62],[2,6.5,4.57],'gold',.22,.6,0)

def blunder_metal():
    # Flared bronze bell-mouth barrel along +X, banded, on a lock plate (Guild work: bronze with gold bands).
    turn([2,0,2.2],X,[(0,1.9),(6,1.85),(14,1.8),(22,1.95),(27,2.4),(30,3.1),(32,3.9),(33.2,4.3),(34,4.1)],'bronze',24)
    turn([34.05,0,2.2],X,[(0,3.6),(.3,3.4),(.6,2.9)],'dark',24)
    for x,r in [(3,2.25),(10,2.2),(18,2.25),(26.2,2.6)]:
        band([x,0,2.2],X,r,1.1,.5,'gold',24)
    turn([-1.5,0,2.2],X,[(0,1.4),(1.2,2.3),(3.6,2.3),(4.2,1.9)],'bronze',20)
    slab([-3.5,0,.4],[9.5,1.2,4.6],'rust',.18,.5,1)
    for s in (-1,1):
        stud([-6,s*.65,1.4],s*Y,.45,'gold')
        stud([-1.5,s*.65,.2],s*Y,.45,'gold')
    # Hammer and frizzen.
    sweep([[-7.5,1.1,2.0],[-8.6,1.1,3.6],[-7.8,1.1,4.6],[-6.6,1.1,4.4]],[.45,.4,.38,.42],'bronze',8)
    slab([-3.6,1.1,3.7],[1.8,.7,2.2],'bronze',.1,.3)
    # Trigger guard and trigger.
    p=[V([-12+7*t,0,-2.6-2.4*sin(pi*t)]) for t in np.linspace(0,1,15)]
    sweep(p,.32,'gold',8)
    sweep([[-8.6,0,-1.1],[-8.9,0,-2.6],[-8.2,0,-3.4]],[.3,.26,.22],'bronze',8)
    # Ramrod pipes under the barrel.
    sweep([[0,0,-.2],[24,0,-.2]],.35,'bronze',8)
    for x in (4,15):
        disc([x,0,-.2],X,.75,.9,'gold',10)
def blunder_wood():
    # Stock: forend under the barrel, wrist and a short club butt.
    polygon([(-31,-3.6),(-29,2.6),(-20,2.8),(-12,1.9),(-6,1.4),(22,1.4),(23,.3),(-6,-.6),(-10,-1.8),(-18,-3.3),(-26,-5.4),(-30,-5.6)],1,0,3.9,.45,'wood')
    for x in [-17,-15.8,-14.6]:
        sweep([[x,-2.05,-2.3],[x+.25,-2.07,-.85],[x+.5,-2.05,.6]],.22,'leather',12)
        sweep([[x,2.05,-2.3],[x+.25,2.07,-.85],[x+.5,2.05,.6]],.22,'leather',12)
    slab([-31,0,-1.5],[1.2,4.2,7.6],'bronze',.15,.4,0)
    # Carved cheek rest and rope binding on the forend.
    for s in (-1,1):
        polygon([(-28,-2.2),(-27,1.4),(-21,1.6),(-20,-1.4)],1,s*2.15,.5,.12,'wood')
    for x in np.linspace(6,20,8):
        sweep([[x,-2.0,-.4],[x,-2.2,.6],[x,0,1.6],[x,2.2,.6],[x,2.0,-.4]],.16,'leather',10)
def blunder_glow():
    # Ichor vial set into the lock plate, feeding the shockwave.
    turn([-11,1.6,1.0],Y,[(0,.2),(.2,1.2),(.8,1.32),(1.6,1.3),(1.9,.8)],'ichor',40)
    band([-11,1.6+.95,1.0],Y,1.32,.5,.3,'ichor',40)
    for a in angles(6):
        d=X*cos(a)+Z*sin(a)
        sweep([V([-11,1.7,1.0])+1.5*d,V([-11,1.7,1.0])+2.4*d],[.14,.06],'ichor',8,False)


models=[
('horn_curved_L','Левый рог',lambda:horn(-1)),
('horn_curved_R','Правый рог',lambda:horn(1)),
('horn_spike','Шип-нарост',spike),
('crystal_cluster','Друза ихора',cluster),
('pauldron','Наплечник',pauldron),
('helm_sentinel','Шлем часового',helm),
('mask_worker','Забрало шахтёра',mask),
('spine_plate','Спинная броня',spine),
('boiler_tank','Ранцевый котёл',boiler),
('arm_crossbow','Наручный арбалет',arm),
('basalt_shoulder','Базальт',basalt),
('chthonian_face','Лицо стража',face),
('weapon_sling','Пращница Гильдии',dict(metal=sling_metal,wood=sling_wood,glow=sling_glow)),
('weapon_gastraphetes','Гастрафет',dict(metal=gastro_metal,wood=gastro_wood)),
('weapon_blunderbuss','Мушкетон Гильдии',dict(metal=blunder_metal,wood=blunder_wood,glow=blunder_glow))]
def build():
    global M
    for name,title,fn in models:
        for suf,func in (fn.items() if isinstance(fn,dict) else [('',fn)]):
            M=Mesh()
            func()
            M.save(name+('_'+suf if suf else ''))


def crossed(q):
    """Broad phase followed by segment/triangle tests for non-coplanar crossings."""
    lo,hi=q.min(axis=1),q.max(axis=1)
    pairs=[]
    for start in range(0,len(q),192):
        end=min(start+192,len(q))
        a=np.arange(start,end)
        overlap=a[:,None]<np.arange(len(q))
        for d in range(3):
            overlap &= (lo[a,d,None]<=hi[:,d]) & (hi[a,d,None]>=lo[:,d])
        i,j=np.where(overlap)
        pairs.append(np.column_stack([i+start,j]))
    pairs=np.vstack(pairs)
    if not len(pairs):return 0
    i,j=pairs.T
    i,j=np.r_[i,j],np.r_[j,i]
    a,b,c=q[j].transpose(1,0,2)
    u,v=b-a,c-a
    dot=lambda x,y:np.einsum('ij,ij->i',x,y)
    eps=1.e-6
    hits=0
    for k in range(3):
        orig=q[i,k]
        d=q[i,k-1]-orig
        n=np.cross(d,v)
        det=dot(u,n)
        t=orig-a
        m=np.cross(t,u)
        inv=np.divide(1.,det,out=np.zeros_like(det),where=abs(det)>1.e-9)
        x=dot(t,n)*inv; y=dot(d,m)*inv; z=dot(v,m)*inv
        hits+=np.count_nonzero((x>eps)&(y>eps)&(x+y<1-eps)&(z>eps)&(z<1-eps))
    return hits
def readmesh(name,inspect=True):
    path=ROOT/(name+'.obj')
    p=[]; uv=[]; normals=[]; f=[]; tags=[]; groups=[]
    for line in path.read_text('ascii').splitlines():
        cmd,*data=line.split()
        if cmd=='v': p.append(data)
        elif cmd=='vt': uv.append(data)
        elif cmd=='vn': normals.append(data)
        elif cmd=='g':
            groups.append((len(f),data[0]))
            tag=data[0].rsplit('_',1)[0]
        elif cmd=='f':
            assert len(data)==3
            f.append([s.split('/') for s in data]); tags.append(tag)
    vi,ti,ni=V(f,int).transpose(2,0,1)-1
    assert min(vi.min(),ti.min(),ni.min())>=0
    p=V(p,float); uv=V(uv,float)[ti]; normals=V(normals,float)[ni]
    q=p[vi]; n,ar,total=geo(p,vi)
    assert np.isfinite(q).all() and np.isfinite(uv).all() and np.isfinite(normals).all()
    assert ar.min()>1e-9 and np.allclose(np.linalg.norm(normals,axis=2),1)
    assert (normals*n[:,None,:]).sum(2).min()>0
    du,dv=(uv[:,1:]-uv[:,:1]).transpose(1,0,2)
    ratio=(du[:,0]*dv[:,1]-du[:,1]*dv[:,0])*1024/ar
    assert ratio.min()>.575 and ratio.max()<1.002,(name,ratio.min(),ratio.max())
    volumes=[]
    for (start,label),(stop,_) in itertools.pairwise(groups+[(len(vi),'')]):
        fi=vi[start:stop]
        edges=collections.Counter(zip(fi.ravel(),np.roll(fi,-1,1).ravel()))
        assert all(k==1 and edges[b,a]==1 for (a,b),k in edges.items())
        neighbors=collections.defaultdict(set)
        for a,b in edges:neighbors[a].add(b)
        seen=set(); queue=[fi[0,0]]
        while queue:
            v=queue.pop()
            if v not in seen:
                seen.add(v); queue.extend(neighbors[v]-seen)
        assert len(seen)==len(neighbors)
        volume=geo(p,fi)[2]
        assert volume>1e-7,(name,label)
        volumes.append(volume)
        if inspect:
            count=crossed(q[start:stop])
            assert not count,(name,label,'self-crossing',count)
    assert 800<=len(f)<=6000,(name,len(f))
    return (q,normals,V(tags)),(name,len(f),p.min(0),p.max(0),len(groups),total)


# Orthographic software renderer. Both depth passes consume the exported OBJ.
palette={
 'bronze':(172,105,55),'rust':(124,60,37),'gold':(233,169,88),
 'dark':(38,40,47),'red':(167,52,30),'leather':(84,42,29),'wood':(135,67,31),
 'horn':(206,174,128),'ivory':(218,210,185),'ichor':(27,217,199),
 'stone':(92,101,110),'basalt':(67,74,89),'coal':(48,52,65)}
def camera(d):
    z=unit(V(d,float))
    x=unit(np.cross(Z,z)); y=np.cross(z,x)
    return np.stack([x,y,z],axis=1).astype('f')
def raster(q,n,tags,w,h,view):
    mat=camera(view)
    p=q@mat
    lo,hi=p.min((0,1)),p.max((0,1))
    scale=min(w/(hi-lo)[0],h/(hi-lo)[1])*.88
    mid=(hi+lo)/2
    p=(p-mid)*V([scale,-scale,scale])+V([w/2,h/2,0])
    zz=np.full((h,w),-1e5,'f')
    if n is not None:
        normal=np.zeros((h,w,3),'f')
        ids=np.zeros((h,w),np.int32)
    a,b,c=p.transpose(1,0,2)
    d=b-a;e=c-a
    det=d[:,0]*e[:,1]-d[:,1]*e[:,0]
    start=np.maximum(0,np.ceil(p.min(1)).astype(int))
    end=np.minimum([w,h,100000],np.floor(p.max(1)).astype(int)+1)
    ticks=np.arange(max(h,w),dtype='f')
    for i in np.flatnonzero(det<-.00001):
        x,y,_=start[i]; r,s,_=end[i]
        if x>=r or y>=s:continue
        u=ticks[None,x:r]-a[i,0];v=ticks[y:s,None]-a[i,1]
        l=(u*e[i,1]-v*e[i,0])/det[i]
        m=(v*d[i,0]-u*d[i,1])/det[i]
        depth=a[i,2]+l*d[i,2]+m*e[i,2]
        clip=zz[y:s,x:r]
        mask=(l>=-1e-6)&(m>=-1e-6)&(l+m<=1.000001)&(depth>clip)
        if not mask.any():continue
        clip[mask]=depth[mask]
        if n is not None:
            ids[y:s,x:r][mask]=i
            g,j,k=n[i]
            normal[y:s,x:r][mask]=g+l[mask,None]*(j-g)+m[mask,None]*(k-g)
    if n is None:return zz,mat,mid,scale
    return zz,mat,mid,scale,normal,ids
def render(data,view,w,h):
    q,n,tags=data
    zz,mat,mid,scale,norm,ids=raster(q,n,tags,w,h,view)
    yy,xx=np.where(zz>-1e4)
    nn=unit(norm[yy,xx])
    d=zz[yy,xx]
    idx=ids[yy,xx]
    xyz=((np.column_stack([xx-w/2,h/2-yy,d]).astype('f')/scale+mid)@mat.T)
    lamp=unit(mat@V([-.52,.81,.62]))
    sz=max(w,h)
    shadow,sm,smid,ss=raster(q,None,None,sz,sz,lamp)
    points=(xyz@sm-smid)*ss
    a,b=(points[:,:2]*[1,-1]+sz/2+.5).astype(int).T
    vis=np.zeros_like(d)
    for dx,dy in [(0,0),(1,0),(-1,0),(0,1),(0,-1)]:
        vis+=(shadow[b+dy,a+dx]<points[:,2]+2.4)*.2
    # Screen space ambient occlusion, falloff with distance.
    ao=np.zeros_like(d)
    ns=nn@mat
    for radius in (.007,.021,.057):
        for t in angles(10,radius*134):
            x=round(w*radius*cos(t));y=round(w*radius*sin(t))
            dif=zz[(yy+y)%h,(xx+x)%w]-d
            length=np.sqrt(dif*dif+x*x+y*y)
            ao+=np.maximum(0,(ns[:,0]*x-ns[:,1]*y+ns[:,2]*dif)/length-.065)/(1+(length/(w*.084))**2)
    ao=np.exp(-ao*.075)
    base=V([palette[t] for t in tags],dtype='f')[idx]
    metal=np.isin(tags,['bronze','rust','gold','red'])[idx]
    glow=(tags=='ichor')[idx]
    rim=unit(mat@V([.82,.33,-.55]))
    light=(.31+.096*ns[:,1]+.84*np.maximum(0,nn@lamp)*(.25+.75*vis))
    color=base*light[:,None]
    color+=np.maximum(0,nn@rim)[:,None]**2*V([74,114,132])
    for direction,amt,spec in [(lamp,vis,1),(rim,1,.97),(unit(mat@V([.35,-.66,.3])),1,.33)]:
        fres=np.maximum(0,nn@unit(direction+mat[:,2]))
        shine=(fres**35*.67+fres**140*.55)*amt*spec*(.28+metal*.74)
        color+=shine[:,None]*[226,210,179]
    color+=np.clip(1-ns[:,2:3],0,1)**4*[23,32,39]
    color[glow]=color[glow]*.85+V([5,104,101])*(.75+.55*ns[glow,1:2])
    color*=ao[:,None]**.9
    # Neutral slate studio with a subtle vignette and emission on ichor only.
    v,u=np.ogrid[:h,:w]
    bg=np.exp(-((u/w-.46)**2*4+(v/h-.42)**2*3))
    pixels=np.uint8([14,18,24]+bg[:,:,None]*[27,31,34])
    pixels[yy,xx]=np.clip(color,0,255).astype('uint8')
    result=Image.fromarray(pixels)
    if glow.any():
        em=np.zeros((h,w),'uint8');em[yy[glow],xx[glow]]=255
        halo=Image.fromarray(em).filter(ImageFilter.GaussianBlur(w*.023))
        result=Image.fromarray(np.uint8(np.minimum(255,pixels+np.asarray(halo)[:,:,None]*V([.012,.11,.105]))))
    return result
views=[( .5,-1,.45),(.5,1,.45),(.32,-1,.23),(.65,-1,.46),(.73,1,.64),(1,-.41,.14),(1,-.36,.19),(-1,-.68,.37),(-1,.52,.33),(.58,1,.84),(.47,-1,.84),(1,-.32,.09),(.32,-1,.55),(.47,-1,.97),(.32,-1,.4)]
def groups(name,fn,inspect):
    files=[name+'_'+s for s in fn] if isinstance(fn,dict) else [name]
    meshes,rows=zip(*(readmesh(f,inspect) for f in files))
    return tuple(np.concatenate(t) for t in zip(*meshes)),rows
def font(size,bold=False,serif=False):
    return ImageFont.truetype('C:/Windows/Fonts/'+('georgia' if serif else ('segoeuib' if bold else 'segoeui'))+'.ttf',size)
def overview(renders,width=480):
    side=width
    h=int(side*.965)
    page=Image.new('RGB',(4*side+5*6,4*h+156),(10,14,19))
    draw=ImageDraw.Draw(page)
    draw.text((30,18),'ПЕПЕЛ ОЛИМПА',font=font(45,serif=True),fill='#f1d4a0')
    draw.text((32,82),'КСАНТА    /    ПРОЦЕДУРНЫЕ МОДЕЛИ     •     БРОНЗА, ПЕПЕЛ И ИХОР',font=font(18,True),fill='#9ab5b7')
    draw.text((page.width-32,53),'14  ФОРМ     /     17  OBJ',font=font(21,True),fill='#e8cc9c',anchor='rm')
    for i,((name,title,_),im) in enumerate(zip(models,renders)):
        col=i%4 if i<12 else (i-12)*2
        x=6+col*(side+6);y=132+(i//4)*(h+6)
        wid=side if i<12 else side*2+6
        page.paste(im.resize((wid,h-57),Image.Resampling.LANCZOS),(x,y))
        draw.rectangle((x,y+h-57,x+wid-1,y+h-1),'#182129')
        draw.text((x+17,y+h-30),f'{i+1:02}',font=font(18,True),anchor='lm',fill='#bc9363')
        draw.text((x+60,y+h-30),title,font=font(23),fill='#ebe9e2',anchor='lm')
    page.save(ROOT/'preview'/'00_overview.png')


def limits(name,q):
    lo,hi=q.min((0,1)),q.max((0,1))
    if name=='weapon_sling':
        assert np.all(lo>=[-27,-4.5,-5.5]) and np.all(hi<=[30,4.5,6])
    if name=='weapon_gastraphetes':
        assert np.all(lo>=[-35,-27,-4]) and np.all(hi<=[38,27,5])
    if name=='weapon_blunderbuss':
        assert np.all(lo>=[-32,-5,-6]) and np.all(hi<=[37,5,7])
    if name in ['crystal_cluster','horn_curved_L','horn_curved_R','horn_spike','pauldron','helm_sentinel','basalt_shoulder']:
        assert abs(lo[2])<1e-6
    if name=='helm_sentinel':
        p=q.reshape(-1,3)
        iris=p[(abs(p[:,0]-11.8)<1e-5)&(abs(np.linalg.norm(p[:,1:]-[0,8],axis=1)-4)<1e-5)]
        assert len(np.unique(iris,axis=0))==24
    return lo,hi
def dims(a):return ' × '.join('%.2f'%v for v in a)
def interval(lo,hi):return ' / '.join(f'{l:.2f}…{h:.2f}' for l,h in zip(lo,hi))
def report(allrows,assemblies):
    total=sum(row[1] for row in allrows)
    components=sum(row[4] for row in allrows)
    lines=['# Пепел Олимпа · процедурные модели','',
        f'Проверено {len(allrows)} OBJ для {len(models)} моделей. Всего {total} треугольников, {components} замкнутых деталей.',
        '', '[Общий вид](preview/00_overview.png) · [Генератор](make_meshes.py)','',
        'Сантиметры. Оси +X вперёд, +Y вправо, +Z вверх. Все замеры получены повторным чтением OBJ. Габариты включают выступающие детали. Границы округлены до сотых долей сантиметра.',
        '', '## Геометрия по файлам','',
        '| OBJ | Треугольники | Размер X × Y × Z, см | Пределы X / Y / Z, см | Оболочки | Σ V, см³ |',
        '|---|---:|---|---|---:|---:|']
    for name,num,lo,hi,numgroups,volume in allrows:
        lines.append(f'| [{name}.obj]({name}.obj) | {num} | {dims(hi-lo)} | {interval(lo,hi)} | {numgroups} | +{volume:.2f} |')
    lines+=['','## Сборки и превью','','| Модель | Треугольники | Размер X × Y × Z, см | Пределы X / Y / Z, см |','|---|---:|---|---|']
    for name,title,num,lo,hi in assemblies:
        lines.append(f'| [{title}](preview/{name}.png) | {num} | {dims(hi-lo)} | {interval(lo,hi)} |')
    lines += ['','## Результаты проверки','',
        '- Все файлы содержат от 800 до 6000 треугольников. Во всех гранях заданы действительные индексы v/vt/vn. Вырожденных треугольников нет.',
        '- Каждое ребро встречается дважды с противоположным обходом. У каждой связной оболочки положительный ориентированный объём. Суммы объёмов учитывают перекрытия накладных деталей несколько раз.',
        '- Внутри отдельных оболочек тест отрезков против треугольников не выявил поперечных пересечений. Соседние детали сборки могут заходить друг в друга. Сквозные прорези имеют внутренние стенки.',
        '- Нормали единичные и направлены в ту же полусферу, что и соответствующая грань. Сглаживание взвешено по углам при вершинах. На рёбрах от 40° нормали разделены.',
        '- UV заданы кубической проекцией по доминирующей оси с повтором через 32 см. Площадь каждого UV-треугольника проверена. Острова могут накладываться и выходить за диапазон 0–1. Для запекания уникальных текстур или света потребуется отдельная развёртка.',
        '', '## Посадка и материалы','',
        '- Рога зеркальны по Y. Расчётная длина центральной линии каждого 45 см. Для прямого шипа размер основания 4 см принят за радиус.',
        '- В друзе девять шестигранных кристаллов на основании около 25 см. Назначить эмиссию на весь crystal_cluster.obj.',
        '- Центр отверстия под линзу шлема (15, 0, 8), диаметр 8 см. Под посадочным ободом находится тёмная заглушка.',
        '- Корпус котла Ø22 × 42 см центрирован в начале координат. Вентили, трубка, бандажи и манометр выступают за корпус.',
        '- Части каждой сборки weapon_* используют общий ноль. Совмещать без смещения и индивидуального центрирования. Суффиксы _metal, _wood и _glow соответствуют металлу, дереву с обмотками и ихору. У гастрафета светящейся части нет.',
        '- У «Пращницы Гильдии» при радиусе 5 см и центре (4, 0, 2) полная окружность доходила бы до Z=7 см. Строгий предел Z=6 см сохранён. Верхний сегмент срезан, ихор доходит до Z=5,88 см и частично скрыт крышкой. Нижняя точка барабана Z=−3 см, крайние точки по X равны −1 и +9 см.',
        '- Превью рассчитаны программно по экспортированным OBJ. Цвета и освещение иллюстративные. Файлы не содержат материалов Unreal Engine. Импорт и посадка на персонажа в редакторе не проверялись.',
        '', '## Повторная генерация','',
        'В этой папке выполнить «py -3.13 -B make_meshes.py». Скрипт перезапишет одноимённые модели, изображения и этот отчёт. NumPy и Pillow находятся в локальной папке .deps. Для подписей используются системные шрифты Windows.','']
    (ROOT/'REPORT.md').write_text('\n'.join(lines),encoding='utf-8')
def main():
    if not __debug__: raise RuntimeError('Run without -O to enable geometry checks.')
    build()
    dest=ROOT/'preview'
    dest.mkdir(exist_ok=True)
    stats=[]; assemblies=[]; renders=[]
    for i,((name,title,fn),view) in enumerate(zip(models,views)):
        data,rows=groups(name,fn,True)
        stats.extend(rows)
        lo,hi=limits(name,data[0])
        assemblies.append((name,title,len(data[0]),lo,hi))
        print('Checked',name,'|',dims(hi-lo),'cm',flush=True)
        w,h=(1280,1080) if i<12 else (2220,940)
        img=render(data,view,w*3//2,h*3//2).resize((w,h),Image.Resampling.LANCZOS)
        img.save(dest/(name+'.png'))
        renders.append(img)
        if len(rows)>1:
            for file,*_ in rows:
                layer=readmesh(file,False)[0]
                img=render(layer,view,1860,840).resize((1550,700),Image.Resampling.LANCZOS)
                img.save(dest/(file+'.png'))
    overview(renders)
    report(stats,assemblies)
    for name in set([s[0] for s in stats]+[s[0] for s in assemblies]+['00_overview']):
        with Image.open(dest/(name+'.png')) as im: im.verify()
    print('Verified',len(stats),'OBJ,',sum(s[1] for s in stats),'triangles')
if __name__=='__main__':main()

