import os,json,time,subprocess,re,shlex
from pathlib import Path
QA=Path('/var/tmp/panelka-feature-qa/final-verified');WINE=os.environ['WINELOADER'];current=QA/'save-as/renamed.pmap';checks=[]
def ctl(*args,ok=True):
    p=subprocess.run([WINE,str(QA/'ui.exe'),*map(str,args)],text=True,capture_output=True,timeout=45)
    if ok and p.returncode:raise AssertionError((args,p.returncode,p.stderr))
    return p.stdout

def wait(fn,name):
    until=time.monotonic()+12
    while time.monotonic()<until:
        r=fn()
        if r:return r
        time.sleep(.08)
    raise AssertionError('timeout: '+name+'\n'+ctl('dialog','#32770',ok=False))
def check(s,t):
    assert t,s;print('PASS:',s,flush=True);checks.append(s)
def cmd(i):ctl('cmd',i);time.sleep(.15)
def file(p):
    wait(lambda:'CLASS=#32770' in ctl('dialog','#32770',ok=False),'file dialog');time.sleep(.35)
    ctl('file','Z:'+str(p).replace('/','\\'))
def error(word):
    r=wait(lambda:(s if 'TEXT=PANELKA - map error' in (s:=ctl('dialog','#32770',ok=False)) else False),'expected error dialog')
    assert word.lower() in r.lower(),r
    ctl('ok');time.sleep(.12)
def save():
    before=current.stat().st_mtime_ns;cmd(102)
    wait(lambda:current.stat().st_mtime_ns!=before,'save')
def rows(kind):return [r for line in current.read_text().splitlines() if line and (r:=shlex.split(line)) and r[0]==kind]
def assets():return {r[3]:(current.parent/r[3]).read_bytes() for r in rows('texture')}|{r[1]:(current.parent/r[1]).read_bytes() for r in rows('sky')}

original=current.read_bytes();original_assets=assets()
(QA/'corrupt.png').write_bytes(b'not a PNG')
cmd(147);file(QA/'corrupt.png');error('decoder failed');save()
check('Corrupt image shows WIC error and leaves document and assets unchanged',current.read_bytes()==original and assets()==original_assets)
cmd(144);save();check('Subdivide at 17x17 refuses overflow without modifying the document',current.read_bytes()==original)
cmd(145);save();check('GUI Smooth rounds current grid without changing its resolution',current.read_bytes()!=original and rows('displacement')[0][2]=='4')
cmd(104);save();check('Undo after Smooth restores exact saved sample data',current.read_bytes()==original)
cmd(149);save();check('Remove sky is saved without deleting the imported file',not rows('sky') and all((current.parent/n).exists() for n in original_assets))
cmd(104);save();check('Undo restores panorama metadata and rotation exactly',current.read_bytes()==original)
# An existing DIFFERENT dependency must not be replaced by Save As.
tex=rows('texture')[0][3];blocked=QA/'blocked/blocked.pmap';conflict=blocked.parent/tex
conflict.parent.mkdir(parents=True,exist_ok=True);conflict.write_bytes(b'author-owned conflicting texture')
cmd(103);file(blocked);error('DIFFERENT asset')
check('Save As refuses conflicting dependency without overwriting it or creating a map',not blocked.exists() and conflict.read_bytes()==b'author-owned conflicting texture')
check('Failed Save As keeps original authoring path and data','renamed.pmap' in ctl('stats') and current.read_bytes()==original and assets()==original_assets)
bad=QA/'bad-map/missing-assets.pmap';bad.write_bytes(original)
cmd(101);file(bad);error('cannot open asset')
check('Open with missing dependencies is transactional and retains current scene','renamed.pmap' in ctl('stats') and 'LIST=9 ' in ctl('stats'))
bad_version=QA/'bad-map/future.pmap';bad_version.write_text('PANELKA_MAP 99\nend\n')
cmd(101);file(bad_version);error('expected PANELKA_MAP')
save();check('Malformed/unsupported map Open does not replace the document or saved bytes','renamed.pmap' in ctl('stats') and current.read_bytes()==original)
cmd(131)
notice=wait(lambda:(s if 'VALID:' in (s:=ctl('dialog','#32770',ok=False)) else False),'F5 success')
ctl('ok');check('F5 validates restored geometry AND referenced assets','534 engine quads' in notice)
cmd(101);file(QA/'deployed/gui-installed.pmap')
wait(lambda:'TITLE=gui-installed.pmap' in ctl('stats'),'open installed map')
check('Reopening the F6-installed map resolves all of its copied dependencies','LIST=9 ' in ctl('stats'))
(QA/'gui-failure-checks.json').write_text(json.dumps(checks,indent=2))
print('GUI FAILURE/EDGE CHECKS:',len(checks),'passed',flush=True)
