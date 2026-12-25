import os,re,subprocess,time,shlex,json,math
from pathlib import Path
Q=Path(os.environ['PANELKA_GUI_QA']); W=os.environ['WINELOADER']; H=str(Q/'ui05.exe')
OUTPUT=os.environ.get('QA_OUTPUT','gui-authored.pmap')
if (Q/'gui'/OUTPUT).exists():raise RuntimeError('Use a new QA_OUTPUT name or a fresh disposable fixture root.')
results=[]
def ui(*args,check=True):
 r=subprocess.run([W,H,*map(str,args)],capture_output=True,text=True,timeout=40)
 if check and r.returncode:raise RuntimeError((args,r.returncode,r.stdout,r.stderr))
 return r.stdout
IDS={k:int(v) for k,v in re.findall(r'(\w+)=(\d+)',ui('ids'))}
def cmd(name):ui('cmd',IDS.get(name,name));time.sleep(.30)
def check(label,value):
 results.append({'label':label,'passed':bool(value)});print(('PASS' if value else 'FAIL')+': '+label,flush=True)
 if not value:raise AssertionError(label)
def native():return ui('get')
def field(n):
 line=next(x for x in native().splitlines() if f' ID={n} ' in x)
 return line.split('TEXT=',1)[1]
def rect(cls):
 line=next(x for x in native().splitlines() if 'CLASS='+cls+' ' in x)
 return tuple(map(int,re.search(r'RECT=([\d,-]+)',line)[1].split(',')))
def mouse(x,y):subprocess.run(['xdotool','mousemove',str(round(x)),str(round(y))],check=True)
def drag(a,b):
 mouse(*a);time.sleep(.12);subprocess.run(['xdotool','mousedown','1'],check=True);time.sleep(.10)
 for i in range(1,5):mouse(a[0]+(b[0]-a[0])*i/4,a[1]+(b[1]-a[1])*i/4);time.sleep(.055)
 subprocess.run(['xdotool','mouseup','1'],check=True);time.sleep(.35)
def click(p):mouse(*p);subprocess.run(['xdotool','click','1'],check=True);time.sleep(.3)
def save(first=False,name=None):
 if name is None:name=OUTPUT
 if first:
  cmd('C_SAVE_AS');time.sleep(.4);ui('file','Z:'+str(Q/'gui'/name).replace('/','\\'));time.sleep(.7)
 else:cmd('C_SAVE')
 p=Q/'gui'/name
 check('saved map exists: '+name,p.exists())
 text=p.read_text();return [shlex.split(x) for x in text.splitlines() if x and not x.startswith('#')]
def rows(records,key):return [x for x in records if x[0]==key]
def box(records):return next(x for x in rows(records,'brush') if x[1]=='3')
def shot(name):subprocess.run(['import','-window','root',str(Q/(name+'.png'))],check=True)
try:
 cmd('C_OPEN');time.sleep(.4);ui('file','Z:'+str(Q/'gui'/'start.pmap').replace('/','\\'));time.sleep(.7)
 ui('select',1);time.sleep(.2);cmd('C_FOCUS')
 check('Scene selection populates Inspector',field(1000)=='Editable test box')
 x0,y0,x1,y1=rect('PanelkaCanvas');ww=x1-x0;hh=y1-y0
 top=(x0+ww//2+1+(ww-ww//2-2)/2,y0+26+(hh//2-27)/2)
 scale=(hh//2-27)/14.4
 cmd('C_ROTATE');drag(top,(top[0]+60,top[1]))
 r=save(True)
 check('real pointer Rotate writes convex vertices',len(rows(r,'convex'))==1 and box(r)[-1]=='6' and float(box(r)[6])>5.4)
 cmd('C_UNDO');r=save();check('pointer Rotate is one Undo',not rows(r,'convex') and box(r)[-1]=='0')
 cmd('C_REDO');r=save();check('pointer Rotate Redo restores geometry',len(rows(r,'polypoint'))==8)
 shot('rotate-preview')
 cmd('C_UNDO');cmd('C_FOCUS');cmd('C_CLIP');drag((top[0],top[1]-105),(top[0],top[1]+105));cmd('C_CLIP_APPLY')
 r=save();check('2D pointer Clip creates two real closed solids',len(rows(r,'brush'))==3 and len(rows(r,'convex'))==2 and len(rows(r,'polyface'))==12)
 cmd('C_UNDO');r=save();check('whole Clip is one Undo',len(rows(r,'brush'))==2 and not rows(r,'convex'))
 ui('select',1);time.sleep(.15);cmd('C_FOCUS');cmd('C_VERTEX')
 corner=(top[0]+4*scale,top[1]-4*scale);drag(corner,(corner[0]+scale,corner[1]))
 r=save();check('pointer edge edit writes custom convex bounds',box(r)[-1]=='6' and abs(float(box(r)[6])-5)<.08)
 cmd('C_UNDO');cmd('C_FOCUS');cmd('C_VERTEX');drag(corner,(top[0]-scale,top[1]+scale))
 r=save();check('invalid interior edge drag is rejected atomically',box(r)[-1]=='0' and not rows(r,'convex'))
 cmd('C_FACE');click(top)
 check('Face Edit shows the UV Inspector',all(f'ID={2200+i} CLASS=Edit' in native() for i in range(5)) and field(2200)=='1')
 for i,v in enumerate([.5,.75,16,-8,37]):ui('set',2200+i,v)
 ui('cmd',1000+IDS['P_APPLY']);time.sleep(.3);r=save()
 uv=next(x for x in rows(r,'uv') if x[1:3]==['3','2'])
 check('Face UV values persist from the real Inspector',list(map(float,uv[3:]))==[.5,.75,16,-8,37])
 cmd('C_ASSETS');time.sleep(.3)
 check('thumbnail browser contains map materials',int(ui('browsercount').strip())>=30)
 ui('field','PanelkaAssetBrowser',70,'50  Metal');time.sleep(.2)
 check('Asset Browser search filters thumbnails',int(ui('browsercount').strip())==1)
 shot('asset-browser')
 ui('button','PanelkaAssetBrowser',74);time.sleep(.3);r=save()
 check('browser applies material to one face only',box(r)[17]=='50' and box(r)[15]=='4' and next(x for x in rows(r,'uv') if x[1:3]==['3','2'])==uv)
 shot('face-uv-inspector')
 cmd('C_FACE_FIT');r=save();fit=next(x for x in rows(r,'uv') if x[1:3]==['3','2'])
 check('Fit calculates persisted face scale',abs(float(fit[3])-8/3)<1e-5 and float(fit[-1])==0)
 cmd('C_FACE_WORLD');r=save();align=next(x for x in rows(r,'uv') if x[1:3]==['3','2'])
 check('Align to World resets explicit mapping',list(map(float,align[3:]))==[1,1,0,0,0])
 cmd('C_CYLINDER');time.sleep(.2)
 check('Cylinder has a visible parameter dialog','Number of sides' in ui('dialog','PanelkaToolSettings'))
 ui('button','PanelkaToolSettings',1);time.sleep(.35);r=save()
 check('Cylinder GUI creates 12 real sides and two caps',len(rows(r,'brush'))==3 and len(rows(r,'convex'))==1 and len(rows(r,'polyface'))==14)
 ui('select',1);time.sleep(.15);cmd('C_BEVEL');time.sleep(.2);ui('button','PanelkaToolSettings',1);time.sleep(.35);r=save()
 check('Bevel GUI creates all-edge rounded solid',len(rows(r,'convex'))==2 and sum(x[1]=='3' for x in rows(r,'polyface'))>6)
 cmd('C_UNDO');r=save();check('Bevel is one Undo in the GUI',box(r)[-1]=='0' and len(rows(r,'convex'))==1)
 cmd('C_MOVE');ui('select',1);time.sleep(.2)
 lx,ly,rx,ry=rect('ListBox');click((lx+14,ly+26+13));r=save()
 check('Scene eye is saved separately from runtime hidden',any(x==['editor','3','1'] for x in rows(r,'editor')) and box(r)[11]=='0')
 click((lx+14,ly+26+13));click((lx+38,ly+26+13));ui('select',1);time.sleep(.2)
 check('locked object cannot be selected for editing',field(1000)=='Select an object')
 r=save();check('Scene lock uses editor flag, not game collision',any(x==['editor','3','2'] for x in rows(r,'editor')) and box(r)[10]=='1')
 click((lx+38,ly+26+13));cmd('C_GROUP_GEOMETRY')
 check('VisGroups hides brush rows but leaves entities',ui('rows').strip().startswith('COUNT=1'))
 r=save();check('VisGroups does not export game-hidden flags',all(x[11]=='0' for x in rows(r,'brush')))
 cmd('C_GROUP_GEOMETRY');ui('select',1);time.sleep(.2);cmd('C_FOCUS');cmd('C_DISPLACE');cmd('C_SCULPT_RADIUS');ui('set',2100,3.5);time.sleep(.1)
 mouse(*top);time.sleep(.3);shot('sculpt-radius-before');drag(top,(top[0],top[1]-42));r=save()
 check('radius brush modifies an existing heightfield',len(rows(r,'displacement'))==1 and float(box(r)[7])>5.5)
 power=int(rows(r,'displacement')[0][2]);heights=[float(v) for row in rows(r,'heightrow') if row[1]=='3' for v in row[3:]]
 check('visible-radius brush moves multiple vertices',len(set(round(x,5) for x in heights))>2 and power==2)
 cmd('C_UNDO');r=save();check('whole radius drag is one Undo',abs(float(box(r)[7])-4)<1e-6)
 cmd('C_REDO');cmd('C_SUBDIVIDE');r=save();check('original Subdivide is still accessible',rows(r,'displacement')[0][2]=='3')
 cmd('C_SCULPT_POINT');cmd('C_FOCUS');time.sleep(.2);shot('sculpt-radius-and-point')
 cmd('C_VALIDATE');time.sleep(.25);check('shared F5 validates the complete GUI-authored result','VALID:' in ui('dialog','#32770'));ui('button','#32770',1)
 check('GUI-authored PMAP3 loads in host runtime',subprocess.run([os.environ.get('PANELKA_HOST','/var/tmp/xbuild/hostbuild/panelka-host'),'--map',str(Q/'gui'/OUTPUT),'inspect'],capture_output=True).returncode==0)
 print('PHASE 1 COMPLETE',flush=True)
finally:
 (Q/'gui-phase1-results.json').write_text(json.dumps(results,indent=2))
