import os,re,shlex,subprocess,time,sys,json
from pathlib import Path
QA=Path('/var/tmp/panelka-feature-qa/final-verified'); EXE=str(QA/'ui.exe'); WINE=os.environ['WINELOADER']
source=QA/'map-source/gui.pmap'; current=source
checks=[]
def ctl(*args,ok=True):
    p=subprocess.run([WINE,EXE,*map(str,args)],capture_output=True,text=True,timeout=45)
    if ok and p.returncode:raise AssertionError(f'UI {args}: {p.returncode}: {p.stderr}')
    return p.stdout

def wait(fn,label,seconds=12):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        v=fn()
        if v:return v
        time.sleep(.06)
    raise AssertionError('Timed out: '+label+'\n'+ctl('get',ok=False)+'\n'+ctl('dialog','#32770',ok=False))

def check(label,test):
    if not test:raise AssertionError(label)
    checks.append(label);print('PASS:',label,flush=True)

def cmd(i):ctl('cmd',i);time.sleep(.10)
def rows(p=current):
    return [shlex.split(x,comments=True) for x in p.read_text(encoding='utf8').splitlines() if x and not x.startswith('#')]
def of(kind,p=None):return [r for r in rows(current if p is None else p) if r and r[0]==kind]
def saved():
    old=current.stat().st_mtime_ns if current.exists() else 0
    cmd(102);wait(lambda:current.exists() and current.stat().st_mtime_ns!=old,'Save '+str(current))

def file_dialog(p):
    wait(lambda:'CLASS=#32770' in ctl('dialog','#32770',ok=False),'file chooser')
    time.sleep(.35)
    ctl('file','Z:'+str(p).replace('/','\\'))

def number(value):
    wait(lambda:'CLASS=PanelkaNumber' in ctl('dialog','PanelkaNumber',ok=False),'number prompt')
    ctl('number',value)

try:
    # The caller has opened Make Hollow on the dedicated fixture's target.
    number('.25');wait(lambda:'LIST=8 ' in ctl('stats'),'Hollow result');saved()
    check('GUI Make Hollow writes six separate shell walls',len(of('brush'))==7 and all(r[1]!='3' for r in of('brush')))
    check('GUI save keeps a backup of original solid map',source.with_suffix('.pmap.bak').is_file())
    cmd(104);saved();check('GUI Undo restores original solid stable ID',len(of('brush'))==2 and any(r[1]=='3' for r in of('brush')))
    cmd(105);saved();check('GUI Redo restores hollow shell',len(of('brush'))==7)
    cmd(136);saved();check('GUI Ramp command persists a real -Z wedge',any(r[24]=='4' for r in of('brush')))
    ctl('combo',1014,3);cmd(1017);saved();check('Inspector changes uphill direction to +X',any(r[24]=='1' for r in of('brush')) and not any(r[24]=='4' for r in of('brush')))
    cmd(143);cmd(122);saved();check('GUI Create Displacement persists 5x5 grid',of('displacement')[0][2]=='2' and len(of('heightrow'))==5)
    before=[list(map(float,r[3:])) for r in of('heightrow')]
    tree=ctl('get');rect=re.search(r'CLASS=PanelkaCanvas RECT=(\d+),(\d+),(\d+),(\d+)',tree)
    assert rect,tree
    left,top,right,bottom=map(int,rect.groups());w=right-left;h=bottom-top
    px=left+w//2+1+(w-w//2-2)//2;py=top+26+(h//2-27)//2
    subprocess.run(['xdotool','mousemove','--sync',str(px),str(py),'mousedown','1','mousemove','--sync',str(px),str(py-70),'mouseup','1'],env=os.environ,check=True)
    time.sleep(.25);saved()
    after=[list(map(float,r[3:])) for r in of('heightrow')]
    check('Real pointer drag sculpts a displacement vertex',after!=before)
    cmd(144);saved();check('GUI Subdivide changes grid to 9x9',of('displacement')[0][2]=='3' and len(of('heightrow'))==9)
    cmd(144);saved();check('GUI second Subdivide changes grid to 17x17',of('displacement')[0][2]=='4' and len(of('heightrow'))==17)
    cmd(104);saved();check('GUI subdivision Undo restores 9x9',of('displacement')[0][2]=='3')
    cmd(105);saved();check('GUI subdivision Redo restores 17x17',of('displacement')[0][2]=='4')
    cmd(147);file_dialog(QA/'brick.png')
    wait(lambda:list((source.parent/'assets').glob('tex*ptx')),'PNG import',seconds=18)
    saved();check('Native WIC PNG import creates custom material record',len(of('texture'))==1 and of('texture')[0][1]=='400')
    tex_path=source.parent/of('texture')[0][3]
    check('Imported tile is console-ready PTX1 64x64',tex_path.read_bytes()[:8]==b'PTX1\x40\0\x40\0')
    check('Imported material applied to selected displacement',any(r[24]=='5' and r[15:21]==['400']*6 for r in of('brush')))
    cmd(148);file_dialog(QA/'panorama.png')
    wait(lambda:list((source.parent/'assets').glob('sky*ptx')),'sky prepared',seconds=12);saved()
    check('GUI sky import persists a relative panorama path',len(of('sky'))==1 and of('sky')[0][1].startswith('assets/'))
    sky_path=source.parent/of('sky')[0][1]
    check('Sky is console-ready PTX1 1024x512',sky_path.read_bytes()[:8]==b'PTX1\0\4\0\2')
    cmd(150);number(45);saved();check('Sky rotation is persisted in radians',abs(float(of('sky')[0][2])-.785398163)<1e-6)
    target=QA/'save-as/renamed.pmap';cmd(103);file_dialog(target)
    wait(lambda:target.is_file(),'Save As completed');current=target
    check('Save As copies referenced texture and sky dependencies',all((target.parent/p).is_file() for p in [of('texture')[0][3],of('sky')[0][1]]))
    check('Save As does not move/delete original authored assets',tex_path.is_file() and sky_path.is_file() and source.is_file())
    deployed=QA/'deployed/gui-installed.pmap';cmd(151);file_dialog(deployed)
    wait(lambda:deployed.is_file(),'F6 deployment')
    ctl('ok')
    check('F6 installs current map and all dependencies',all((deployed.parent/p).is_file() for p in [of('texture')[0][3],of('sky')[0][1]]))
    check('F6 retains the authoring document path','renamed.pmap' in ctl('stats'))
    report={'checks':checks,'source':str(source),'save_as':str(target),'deployed':str(deployed)}
    (QA/'gui-smoke.json').write_text(json.dumps(report,ensure_ascii=False,indent=2))
    print(f'GUI CHECKS: {len(checks)} passed',flush=True)
except Exception as e:
    print('FAIL:',e,flush=True)
    (QA/'gui-partial.json').write_text(json.dumps(checks,ensure_ascii=False,indent=2))
    raise
