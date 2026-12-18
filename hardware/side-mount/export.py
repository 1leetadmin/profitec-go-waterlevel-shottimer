import trimesh,numpy as np,os
from trimesh.transformations import rotation_matrix as RM
OUT='/mnt/project-files/e61-shot-timer/3d-print/side-mount'
os.makedirs(OUT,exist_ok=True)
names={'opt1_L':('option1-side-plate-LEFT-panel-frame', -1),
       'opt1_R':('option1-side-plate-RIGHT-panel-frame', 1),
       'opt2_L':('option2-slide-on-LEFT-panel-frame', -1),
       'opt2_R':('option2-slide-on-RIGHT-panel-frame', 1)}
res=[]
for k,(n,s) in names.items():
    m=trimesh.load(k+'.stl')
    m.apply_transform(RM(-np.pi/2*(-s) if False else (np.pi/2 if s>0 else -np.pi/2),[0,1,0]))
    # check face down: want mounting face (|x|=26) at min z
    b=m.bounds; m.apply_translation([-(b[0][0]+b[1][0])/2,-(b[0][1]+b[1][1])/2,-b[0][2]])
    res.append((n,m))
b=trimesh.load('bracket.stl')
b.apply_transform(RM(-np.pi/2,[0,1,0]))  # back face (x=-29) on the bed, rail up
bb=b.bounds; b.apply_translation([-(bb[0][0]+bb[1][0])/2,-(bb[0][1]+bb[1][1])/2,-bb[0][2]])
res.append(('option2-slide-on-wall-bracket',b))
lid=trimesh.load('/home/claude/profitec-go-waterlevel-shottimer/hardware/Lid v10.stl')
res.append(('lid-v10-use-with-both-options',lid))
for n,m in res:
    m.export(f'{OUT}/{n}.stl'); m.export(f'{OUT}/{n}.3mf')
    chk=trimesh.load(f'{OUT}/{n}.3mf',force='mesh')
    print(n, m.bounds.round(1).tolist(), m.is_watertight, round(chk.volume,1))
