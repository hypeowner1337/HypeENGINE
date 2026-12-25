"""Extra real Win32/WIC acceptance. Run after phase1; disposable files only."""
import os,hashlib
os.environ.setdefault("QA_OUTPUT","gui-assets.pmap")
exec(compile((__import__('pathlib').Path(__file__).with_name('gui_phase1.py')).read_text().split('\ntry:\n',1)[0], 'gui-common', 'exec'))
OUTPUT=os.environ.get('QA_OUTPUT','gui-assets.pmap')
if (Q/'gui'/OUTPUT).exists():raise RuntimeError('Use a new QA_OUTPUT name or fresh fixture root.')
def reopen(name):
 cmd('C_OPEN');time.sleep(.35);ui('file','Z:'+str(Q/'gui'/name).replace('/','\\'));time.sleep(.5)
def keyboard(*keys):
 subprocess.run(['xdotool','key',*keys],check=True);time.sleep(.2)
def dismiss(expected):
 text=ui('dialog','#32770');check('actionable rejection: '+expected,expected.lower() in text.lower());ui('button','#32770',1);time.sleep(.25)
def rawsave():
 cmd('C_SAVE');return [shlex.split(x) for x in (Q/'gui'/OUTPUT).read_text().splitlines() if x and not x.startswith('#')]
def samples(records):
 b=box(records);lo,hi=float(b[4]),float(b[7]);return [lo+float(v)*(hi-lo) for x in rows(records,'heightrow') if x[1]=='3' for v in x[3:]]
try:
 reopen('start.pmap');ui('select',1);time.sleep(.2);cmd('C_FOCUS')
 x0,y0,x1,y1=rect('PanelkaCanvas');ww=x1-x0;hh=y1-y0
 top=(x0+ww//2+1+(ww-ww//2-2)/2,y0+26+(hh//2-27)/2)
 cmd('C_FACE');click(top);cmd('C_ASSETS')
 before=int(ui('browsercount').strip());ui('field','PanelkaAssetBrowser',75,'Z:\\missing-panelka-images');ui('button','PanelkaAssetBrowser',76);time.sleep(.3)
 check('bad image folder keeps previous thumbnails and reports the path error',int(ui('browsercount').strip())==before and 'Folder is missing' in ui('dialog','PanelkaAssetBrowser'))
 images=Q/'images';images.mkdir(exist_ok=True)
 (images/'broken.png').write_bytes(b'not an image');(images/'nested').mkdir(exist_ok=True)
 (images/'nested'/'ignored.png').write_bytes((images/'sand.png').read_bytes())
 fingerprints={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in images.glob('*.png')}
 ui('field','PanelkaAssetBrowser',75,'Z:'+str(images).replace('/','\\'));ui('button','PanelkaAssetBrowser',76);time.sleep(.45)
 state=ui('dialog','PanelkaAssetBrowser')
 check('folder thumbnail browser reads PNGs, skips corrupt files and does not recurse',int(ui('browsercount').strip())==2 and '1 skipped/unreadable' in state)
 shot('folder-browser-final');ui('field','PanelkaAssetBrowser',70,'sand.png');time.sleep(.2)
 check('folder-image search selects the requested thumbnail',int(ui('browsercount').strip())==1)
 ui('button','PanelkaAssetBrowser',74);time.sleep(.35);r=save(True)
 check('folder import registers one portable map-relative texture and changes only the selected face',len(rows(r,'texture'))==1 and box(r)[17]=='400' and box(r)[15]=='4')
 texture=rows(r,'texture')[0][3];asset=Q/'gui'/texture
 check('folder import writes console-ready PTX and leaves source PNGs unchanged',asset.exists() and asset.read_bytes()[:4]==b'PTX1' and all(hashlib.sha256((images/n).read_bytes()).hexdigest()==v for n,v in fingerprints.items()))
 check('folder-imported result loads in the real shared runtime',subprocess.run([os.environ.get('PANELKA_HOST','/var/tmp/xbuild/hostbuild/panelka-host'),'--map',str(Q/'gui'/OUTPUT),'inspect'],capture_output=True).returncode==0)
 original=r
 ui('set',2200,0);ui('cmd',1000+IDS['P_APPLY']);time.sleep(.25);dismiss('Invalid UV');r=rawsave()
 check('invalid UV Inspector input does not change saved geometry',r==original)
 ui('set',2200,1);cmd('C_MOVE');ui('select',1);time.sleep(.2)
 cmd('C_BEVEL');ui('field','PanelkaToolSettings',50,100);ui('button','PanelkaToolSettings',1);time.sleep(.3);dismiss('Bevel needs');check('invalid Bevel is atomic in the GUI',rawsave()==original)
 cmd('C_CYLINDER');ui('field','PanelkaToolSettings',53,2);ui('button','PanelkaToolSettings',1);time.sleep(.3);dismiss('Cylinder rejected');check('invalid Cylinder is atomic in the GUI',rawsave()==original)
 cmd('C_ROTATE');ui('set',2104,0);cmd('C_ROTATE_APPLY');dismiss('Angle / snap step');check('zero Rotate step is not silently replaced with a stale value',rawsave()==original)
 ui('set',2104,-30);cmd('C_ROTATE_APPLY');r=rawsave();check('negative numeric Rotate angle applies real geometry',len(rows(r,'convex'))==1 and len(rows(r,'polypoint'))==8)
 cmd('C_UNDO');r=rawsave();check('numeric Rotate Undo restores original textured primitive',r==original)
 cmd('C_MOVE');cmd('C_DISPLACE');cmd('C_SCULPT_RADIUS');ui('set',2100,'nan');drag(top,(top[0],top[1]-30));dismiss('Radius must');r=rawsave();check('invalid radius cannot start a partial sculpt stroke',max(samples(r))-min(samples(r))<.0001)
 ui('set',2100,3.5);ui('set',2101,.5);drag(top,(top[0],top[1]-45));r=rawsave();raised=samples(r);check('radius brush strength is read from the visible field',max(raised)>4.8 and min(raised)<4.01)
 cmd('C_UNDO');rawsave();cmd('C_SCULPT');cmd('C_FOCUS');drag(top,(top[0],top[1]-30));r=rawsave();h=samples(r);check('original H shortcut performs single-point Y editing',sum(abs(x-4)>.001 for x in h)==1)
 cmd('C_UNDO');cmd('C_FOCUS');subprocess.run(['xdotool','keydown','Shift_L'],check=True)
 try:drag(top,(top[0],top[1]-30))
 finally:subprocess.run(['xdotool','keyup','Shift_L'],check=True)
 r=rawsave();h=samples(r);check('original Shift-wide point sculpt still affects a patch',sum(abs(x-4)>.001 for x in h)>1)
 cmd('C_UNDO');cmd('C_FOCUS');cmd('C_SCULPT_RADIUS');ui('set',2100,3.5);ui('set',2101,1);drag(top,(top[0],top[1]-40));r=rawsave();peak=max(samples(r))
 ui('combo',2102,1);drag(top,(top[0],top[1]-25));r=rawsave();check('visible Smooth radius mode reduces the selected peak',max(samples(r))<peak-.05)
 # Flatten starts on the side of the raised patch, so the sampled target is below the peak.
 ui('combo',2102,2);offset=(top[0]+35,top[1]);drag(offset,(offset[0],offset[1]-35));r=rawsave();check('Flatten radius mode persists a valid changed surface',r!=original and len(set(round(x,4) for x in samples(r)))>2)
 cmd('C_MOVE');ui('select',1);cmd('C_FOCUS');cmd('C_CUT');time.sleep(.3);shot('cutaway-on');cmd('C_CUT');time.sleep(.3);shot('cutaway-off');r=rawsave()
 check('Cutaway toggle never modifies geometry or runtime flags',all(x[11]=='0' for x in rows(r,'brush')))
 rbefore=r;reopen('start.pmap');reopen(OUTPUT);r=rawsave();check('PMAP3 asset/sculpt save-reload is exact through the editor',r==rbefore)
 cmd('C_VALIDATE');check('reloaded folder-imported sculpt passes F5','VALID:' in ui('dialog','#32770'));ui('button','#32770',1)
 check('reloaded GUI result passes shared game loading',subprocess.run([os.environ.get('PANELKA_HOST','/var/tmp/xbuild/hostbuild/panelka-host'),'--map',str(Q/'gui'/OUTPUT),'inspect'],capture_output=True).returncode==0)
 print('PHASE 2 COMPLETE',flush=True)
finally:
 (Q/'gui-phase2-results.json').write_text(json.dumps(results,indent=2))
