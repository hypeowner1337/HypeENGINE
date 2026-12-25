#!/usr/bin/env python3
"""Native editor PTX workflow; start Editor on a NEW fixture before running.
Uses ui05.exe (0.5.0 harness) for unchanged command IDs and native_ui.exe for dialogs.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import time
from PIL import Image, ImageDraw, ImageFont
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--ui',type=Path,required=True);p.add_argument('--ui05',type=Path,required=True)
p.add_argument('--map',type=Path,required=True);p.add_argument('--library',type=Path,required=True)
p.add_argument('--png',type=Path,required=True);p.add_argument('--results',type=Path,required=True);p.add_argument('--shots',type=Path,required=True)
a=p.parse_args();runner=os.environ['WINELOADER'];env=dict(os.environ,LANG='C.UTF-8',LC_ALL='C.UTF-8');checks=[]
def win(p):return 'Z:'+str(Path(p).resolve()).replace('/','\\')
def exe(tool,*args):
 r=subprocess.run([runner,str(tool),*map(str,args)],capture_output=True,env=env,timeout=15)
 if r.returncode:raise RuntimeError((args,r.returncode,r.stderr))
 return r.stdout.decode('utf-8').replace('\r','').strip()
def ui(op,*v,cls='PanelkaEditor'):return exe(a.ui,cls,op,*v)
def old(*v):return exe(a.ui05,*v)
IDS=dict(line.split('=')for line in old('ids').splitlines())
IDS.update(line.split('=')for line in exe(a.ui,'editor-ids').splitlines())
def cmd(n):old('cmd',IDS[n]);time.sleep(.1)
def check(n,v):checks.append({'name':n,'pass':bool(v)});print(('PASS: 'if v else'FAIL: ')+n,flush=True)
def wait(fn):
 end=time.monotonic()+12
 while time.monotonic()<end:
  if fn():return
  time.sleep(.06)
 raise TimeoutError(ui('dump'))
def rows():return [shlex.split(s) for s in a.map.read_text(encoding='utf-8-sig').splitlines() if s and not s.startswith('#')]
def textures():return [r for r in rows() if r[0]=='texture']
def save():
 stamp=a.map.stat().st_mtime_ns
 cmd('C_SAVE');wait(lambda:a.map.stat().st_mtime_ns!=stamp)
def copied(t):return a.map.parent/t[3]
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def dialog_open():
 return subprocess.run([runner,str(a.ui),'#32770','dump'],capture_output=True,env=env).returncode==0
def choose(p,info=False):
 wait(dialog_open);ui('file',win(p),cls='#32770')
 if not info:wait(lambda:not dialog_open())
source=a.library/'01_brick.ptx';original=digest(source)
old('select',1);cmd('C_IMPORT_TEX');choose(source);time.sleep(.25);save()
t=textures();check('Ctrl+I accepts a prepared 64x64 PTX',len(t)==1 and t[0][1]=='400')
check('imported dependency is byte-identical to prepared library',len(t)==1 and digest(copied(t[0]))==original)
asset=copied(t[0]);cmd('C_UNDO');save();check('PTX import is one Undo without deleting dependency',not textures() and asset.exists())
cmd('C_REDO');save();check('Redo restores same prepared asset binding',textures()==t)
cmd('C_ASSETS');ui('set',75,win(a.library),cls='PanelkaAssetBrowser');ui('cmd',76,cls='PanelkaAssetBrowser')
wait(lambda:int(ui('count',71,cls='PanelkaAssetBrowser'))>=44)
check('Asset Browser folder enumerates prepared PTX library',int(ui('count',71,cls='PanelkaAssetBrowser'))==44)
ui('set',70,'02_brick',cls='PanelkaAssetBrowser');wait(lambda:ui('count',71,cls='PanelkaAssetBrowser')=='1')
check('prepared PTX thumbnails support search',ui('count',71,cls='PanelkaAssetBrowser')=='1')
a.shots.mkdir(parents=True,exist_ok=True)
shot=a.shots/'editor-prepared-ptx.png'
subprocess.run(['import','-window','root',str(shot)],env=dict(env,DISPLAY=':99'),check=True)
with Image.open(shot) as im:
 capture=im.convert('RGB')
labelled=Image.new('RGB',(capture.width,capture.height+28),(20,24,30));labelled.paste(capture,(0,28))
font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',14)
ImageDraw.Draw(labelled).text((14,5),'WINE / XVFB - REAL EDITOR EXE / NOT NATIVE WINDOWS ACCEPTANCE',font=font,fill=(255,202,96))
labelled.save(shot)
ui('select',71,0,cls='PanelkaAssetBrowser');ui('cmd',74,cls='PanelkaAssetBrowser');time.sleep(.25);save()
t=textures();check('browser imports second prepared material',len(t)==2 and [r[1]for r in t]==['400','401'])
check('browser copies PTX without reconversion',len(t)==2 and digest(copied(t[1]))==digest(a.library/'02_brick.ptx'))
brush=next(r for r in rows() if r[:2]==['brush','3'])
check('prepared material applied to selected brush',all(x=='401' for x in brush[15:21]))
cmd('C_IMPORT_TEX');choose(a.png);time.sleep(.25);save();t=textures()
check('ordinary PNG import still works alongside PTX',len(t)==3 and [r[1]for r in t]==['400','401','402'])
check('PNG path uses same deterministic area conversion',len(t)==3 and digest(copied(t[2]))==digest(a.library/'03_brick.ptx'))
# F5 success is a real modal result. Close it, then install via actual F6 dialog.
cmd('C_VALIDATE');time.sleep(.2);dialog=ui('dump',cls='#32770')
check('F5 validates map and all prepared assets','valid' in dialog.lower() and 'error' not in dialog.lower())
ui('cmd',1,cls='#32770');time.sleep(.15)
installed=a.map.parent/'installed'/'ptx-qa.pmap';installed.parent.mkdir(exist_ok=True)
cmd('C_DEPLOY')
choose(installed,info=True);wait(installed.exists)
check('F6 writes installed map',installed.exists())
ui('cmd',1,cls='#32770');time.sleep(.1)
if installed.exists():
 rec=[shlex.split(s) for s in installed.read_text(encoding='utf-8-sig').splitlines() if s.startswith('texture ')]
 check('F6 carries all exact PTX dependencies',len(rec)==3 and all((installed.parent/r[3]).read_bytes()==copied(r).read_bytes() for r in rec))
check('prepared library source remains untouched',digest(source)==original)
check('authoring map remains available after deployment',a.map.is_file())
summary={'kind':'real editor EXE under Wine/Xvfb, not native Windows acceptance','checks':checks,'passed':sum(c['pass']for c in checks),'failed':sum(not c['pass']for c in checks)}
a.results.write_text(json.dumps(summary,indent=2)+'\n');print(json.dumps({k:v for k,v in summary.items()if k!='checks'},indent=2))
ui('close');raise SystemExit(bool(summary['failed']))
