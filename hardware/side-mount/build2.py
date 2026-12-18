import trimesh, numpy as np
from trimesh.transformations import rotation_matrix as RM
exec(open('build.py').read().split("out={}")[0])   # reuse plate(), bracket(), helpers
from scipy.spatial import ConvexHull
def hull(ms):
    return trimesh.convex.convex_hull(np.vstack([m.vertices for m in ms]))
out={}
out['opt1']=U([frame,plate('L'),plate('R')])
out['opt2']=U([frame,plate('L',groove=True),plate('R',groove=True)])
out['bracket']=bracket()
YC=5.9
def cover(xp, ztop=22.6, zbot=150.0, ext=False):
    yo0,yo1=YC-8,YC+8; yi0,yi1=YC-6,YC+6
    if ext:
        outer=B(xp,xp+10,yo0,yo1,0,100); inner=B(xp-1,xp+8,yi0,yi1,-1,101)
        fl=[B(xp,xp+2,yo0-4,yo0+0.5,0,100),B(xp,xp+2,yo1-0.5,yo1+4,0,100)]
        return U([D(outer,inner)]+fl)
    bo=B(xp,9.5,yo0,yo1,ztop,46); to=B(xp,xp+10,yo0,yo1,70,71)
    bi=B(xp-1,7.5,yi0,yi1,ztop-1,46); ti=B(xp-1,xp+8,yi0,yi1,70,71)
    outer=U([hull([bo,to]),B(xp,xp+10,yo0,yo1,70.5,zbot)])
    inner=U([hull([bi,ti]),B(xp-1,xp+8,yi0,yi1,70.5,zbot+1)])
    shell=D(outer,inner)
    fl=[B(xp,xp+2,yo0-4,yo0+0.5,ztop,zbot),B(xp,xp+2,yo1-0.5,yo1+4,ztop,zbot)]
    return U([shell]+fl)
out['cover1']=cover(-26.0)
out['cover2']=cover(-29.0)
out['coverext1']=cover(-26.0,ext=True)
out['coverext2']=cover(-29.0,ext=True)
for k,m in out.items():
    m.export(f'r_{k}.stl'); print(k,m.is_watertight,len(m.split()),m.bounds.round(1).tolist(),round(m.volume,1))
# checks
plug=B(-6.5,6.0,2.4,9.4,17.5,40.0)
for c,f in (('cover1','opt1'),('cover2','opt2')):
    i=trimesh.boolean.intersection([out[c],out[f]],engine='manifold'); print(c,'vs case overlap',0 if i.is_empty else round(i.volume,2))
    i=trimesh.boolean.intersection([out[c],plug],engine='manifold'); print(c,'vs plug overlap',0 if i.is_empty else round(i.volume,2))
    # turned round for the other side: rotate 180 about vertical axis through (0, YC)
    r=out[c].copy();r.apply_transform(RM(np.pi,[0,0,1],[0,YC,0]))
    i=trimesh.boolean.intersection([r,out[f]],engine='manifold'); print(c,'turned round vs case',0 if i.is_empty else round(i.volume,2))
    i=trimesh.boolean.intersection([r,plug],engine='manifold'); print(c,'turned round vs plug',0 if i.is_empty else round(i.volume,2))
b=out['bracket']
i=trimesh.boolean.intersection([out['opt2'],b],engine='manifold');print('bracket left',0 if i.is_empty else i.volume)
br=b.copy();br.apply_transform(RM(np.pi,[0,0,1],[0,16.2,0]))
i=trimesh.boolean.intersection([out['opt2'],br],engine='manifold');print('bracket right',0 if i.is_empty else i.volume)
for k in ('opt1','opt2'):
    i=trimesh.boolean.intersection([out[k],lidA],engine='manifold');print(k,'lid overlap',0 if i.is_empty else i.volume)
