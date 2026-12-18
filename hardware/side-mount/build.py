import trimesh, numpy as np
from trimesh.creation import box, cylinder
R='/home/claude/profitec-go-waterlevel-shottimer/hardware/'
frame=trimesh.load(R+'Frame v15 straight USB-C.stl')
lid=trimesh.load(R+'Lid v10.stl')
T=np.eye(4);T[0,0]=-1;T[1,1]=-1;T[1,3]=11.5
lidA=lid.copy();lidA.apply_transform(T)   # lid in assembled position

def B(x0,x1,y0,y1,z0,z1):
    return box(bounds=[[x0,y0,z0],[x1,y1,z1]])
def cylY(r,y0,y1,x=0,z=0,sec=96):
    c=cylinder(radius=r,height=y1-y0,sections=sec)
    M=trimesh.transformations.rotation_matrix(np.pi/2,[1,0,0]);c.apply_transform(M)
    c.apply_translation([x,(y0+y1)/2,z]);return c
def cylX(r,x0,x1,y,z,sec=64):
    c=cylinder(radius=r,height=x1-x0,sections=sec)
    M=trimesh.transformations.rotation_matrix(np.pi/2,[0,1,0]);c.apply_transform(M)
    c.apply_translation([(x0+x1)/2,y,z]);return c
U=lambda ms: trimesh.boolean.union(ms,engine='manifold')
D=lambda a,b: trimesh.boolean.difference([a,b] if not isinstance(b,list) else [a]+b,engine='manifold')

# lid grown by ~0.35 mm (clearance), approximated by shifted copies
sh=[]
for dx in (-0.35,0,0.35):
  for dz in (-0.35,0,0.35):
    for dy in (-0.35,0,0.35):
      c=lidA.copy();c.apply_translation([dx,dy,dz]);sh.append(c)
lidGrow=U(sh)

PLATE=6.0           # mounting plate thickness
XF=20.0+PLATE       # mounting face at |x| = 26
YLEN=32.4; Z0=-20.0; Z1=22.4
MAG_R=6.2; MAG_D=5.2  # pockets for 12 x 5 mm disc magnets

def plate(side, groove=False):
    s=-1 if side=='L' else 1   # L: plate on -x (machine's left panel)
    xa,xb=sorted([s*XF, s*14.5])
    P=B(xa,xb,0,YLEN,Z0,Z1)
    P=D(P,[cylY(19.6,-1,4.5),cylY(20.35,4.5,40)])
    P=D(P,lidGrow)
    # keep only the outside: remove anything inside the foot cavity area x within +-14.5
    face=s*XF
    if not groove:
        pk=[]
        for z in (-12.0,12.0):
            x0,x1=sorted([face, face - s*MAG_D])
            pk.append(cylX(MAG_R,x0-0.01*(s<0),x1+0.01*(s>0),16.2,z))
        P=D(P,pk)
    else:
        # dovetail groove along z: open at the bottom (z=+22.4, the end that
        # points down when mounted), closed 3.4 mm below the top, so the case
        # drops down onto the rail and hangs on the closed end
        P=D(P,dovetail(face, s, 10.0, 14.0, 3.0, Z0+3.4, Z1+1))
    return P

def dovetail(face, s, wmouth, wbase, depth, z0, z1, yc=16.2):
    # trapezoid prism: mouth on the mounting face, wider at depth (into the case)
    from shapely.geometry import Polygon
    from shapely.geometry.polygon import orient
    pts2=[(face+s*0.1, yc-wmouth/2),(face+s*0.1, yc+wmouth/2),
          (face - s*depth, yc+wbase/2),(face - s*depth, yc-wbase/2)]
    poly=orient(Polygon(pts2))
    m=trimesh.creation.extrude_polygon(poly,height=z1-z0)
    m.apply_translation([0,0,z0])
    # extend slightly past the face so the groove opens cleanly
    m2=m.copy();
    return m

def bracket():
    # left-hand bracket: plate x in [-29,-26]; rail fits the groove with 0.2 mm side and 0.3 mm depth clearance
    s=-1
    base=B(-29.0,-26.0,0,YLEN,Z0,Z1)
    rail=dovetail(-26.0, s, 9.6, 13.6, 2.7, Z0+3.4+0.4, Z1)
    # rail must start at the plate face: dovetail() builds from face inward (toward +x for s=-1)
    return U([base,rail])

out={}
for side in ('L','R'):
    out[f'opt1_{side}']=U([frame,plate(side)])
    out[f'opt2_{side}']=U([frame,plate(side,groove=True)])
out['bracket']=bracket()
for k,m in out.items():
    m.export(f'{k}.stl')
    print(k, m.is_watertight, m.body_count if hasattr(m,'body_count') else len(m.split()), m.bounds.round(2).tolist(), round(m.volume,1))
# interference checks with the lid in place
for k in ('opt1_L','opt1_R','opt2_L','opt2_R'):
    i=trimesh.boolean.intersection([out[k],lidA],engine='manifold')
    print(k,'lid overlap mm3', round(i.volume,3) if not i.is_empty else 0)
