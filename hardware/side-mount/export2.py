import trimesh,numpy as np,os,glob
from trimesh.transformations import rotation_matrix as RM
OUT='/mnt/project-files/e61-shot-timer/3d-print/side-mount'
for f in glob.glob(OUT+'/option*')+glob.glob(OUT+'/lid-*'): os.remove(f)
files={'opt1':'option1-side-plate-frame-fits-either-side','opt2':'option2-slide-on-frame-fits-either-side',
 'bracket':'option2-wall-bracket-fits-either-side','cover1':'option1-cable-cover','cover2':'option2-cable-cover',
 'coverext1':'option1-cable-cover-extension-100mm','coverext2':'option2-cable-cover-extension-100mm'}
for k,n in files.items():
    m=trimesh.load(f'r_{k}.stl'); m.apply_transform(RM(-np.pi/2,[0,1,0]))
    b=m.bounds; m.apply_translation([-(b[0][0]+b[1][0])/2,-(b[0][1]+b[1][1])/2,-b[0][2]])
    m.export(f'{OUT}/{n}.stl'); m.export(f'{OUT}/{n}.3mf')
    sel=(m.face_normals[:,2]<-0.99)&(m.triangles_center[:,2]<0.05)
    chk=trimesh.load(f'{OUT}/{n}.3mf',force='mesh')
    print(n, m.extents.round(1).tolist(), 'bed mm2',round(m.area_faces[sel].sum()), m.is_watertight, abs(chk.volume-m.volume)<0.1)
lid=trimesh.load('/home/claude/profitec-go-waterlevel-shottimer/hardware/Lid v10.stl')
lid.export(f'{OUT}/lid-v10-use-with-both-options.stl');lid.export(f'{OUT}/lid-v10-use-with-both-options.3mf')
