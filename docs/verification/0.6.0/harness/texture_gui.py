#!/usr/bin/env python3
"""Drive an already-running real PanelkaTexture.exe via native controls.
Requires native_ui.exe, generated inputs (see README), Wine and Xvfb for shots.
No application test hooks; the worker/dialog/list controls are production code.
"""
import argparse
import csv
import hashlib
import json
import os
import re
from pathlib import Path
import subprocess
import time
from PIL import Image, ImageDraw, ImageFont
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--ui',type=Path,required=True)
p.add_argument('--work',type=Path,required=True)
p.add_argument('--results',type=Path,required=True)
p.add_argument('--shots',type=Path,required=True)
a=p.parse_args()
runner=os.environ['WINELOADER'];env=dict(os.environ,LANG='C.UTF-8',LC_ALL='C.UTF-8')
checks=[]

def win(p):return 'Z:'+str(Path(p).resolve()).replace('/','\\')
def ui(op,*args,cls='PanelkaTextureTool',allow=False):
 r=subprocess.run([runner,str(a.ui),cls,op,*map(str,args)],capture_output=True,env=env,timeout=15)
 if r.returncode and not allow:raise RuntimeError((op,args,r.returncode,r.stderr))
 return r.stdout.decode('utf-8').replace('\r','').strip()
def check(n,v):checks.append({'name':n,'pass':bool(v)});print(('PASS: 'if v else'FAIL: ')+n,flush=True)
def wait(fn,seconds=15):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  if fn():return True
  time.sleep(.06)
 raise TimeoutError(ui('dump'))
def shot(name):
 a.shots.mkdir(parents=True,exist_ok=True);target=a.shots/(name+'.png')
 # Let the real application's pending WM_PAINTs reach the X11 display. No
 # application repaint hook is used: resize artifacts must remain observable.
 time.sleep(.2)
 subprocess.run(['import','-window','root',str(target)],env=dict(env,DISPLAY=':99'),check=True)
 with Image.open(target) as im:
  rect=tuple(map(int,re.search(r'RECT=([\d,-]+)',ui('dump'))[1].split(',')))
  crop=im.crop(rect).convert('RGB')
 labelled=Image.new('RGB',(crop.width,crop.height+28),(20,24,30));labelled.paste(crop,(0,28))
 font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',14)
 ImageDraw.Draw(labelled).text((14,5),'WINE / XVFB - REAL WINDOWS EXE / NOT NATIVE WINDOWS ACCEPTANCE',font=font,fill=(255,202,96))
 labelled.save(target)
def queue(folder):
 ui('set',100,win(folder));ui('cmd',102);wait(lambda:int(ui('count',112))>0)
def done():return ui('enabled',109)=='1' and ('Complete:'in ui('get',116) or 'Cancelled:'in ui('get',116))

src=a.work/'input';out=a.work/'gui-verified-output'
before={p:hashlib.sha256(p.read_bytes()).hexdigest() for p in src.rglob('*') if p.is_file()}
ui('cmd',106);ui('check',107,0);ui('set',103,win(out));queue(src)
check('folder queues the entire 45-file batch',int(ui('count',112))==45)
check('selected texture has actual 64x64 preview metadata','64 x 64 pixels' in ui('get',114))
ui('size',1110,720);layout=ui('dump')
main=tuple(map(int,re.search(r'RECT=([\d,-]+)',layout)[1].split(',')))
controls=[tuple(map(int,x.split(',')))for x in re.findall(r'RECT=([\d,-]+)',layout)[1:]]
check('all native controls fit a 1110x720 window',all(r[0]>=main[0] and r[2]<=main[2] and r[1]>=main[1] and r[3]<=main[3] for r in controls))
shot('texture-720-fit')
ui('size',1180,840)
shot('texture-queue')
ui('combo',108,1);check('nearest mode is reflected in preview','Nearest' in ui('get',114))
ui('combo',108,0);check('area mode is reflected in preview','Area' in ui('get',114))
ui('cmd',109)
wait(done,30)
status=ui('get',116)
check('worker completes good files and reports one bad file','44 written, 0 reused, 1 errors, 0 cancelled' in status)
check('native result cells updated',ui('cell',112,0,1)=='Written' and ui('cell',112,44,1)=='ERROR')
ui('select',112,44);wait(lambda:'failed' in ui('get',113).lower())
check('per-file WIC error is visible in selectable detail','decoder failed' in ui('get',113).lower())
shot('texture-batch-error-report')
reports=sorted(out.glob('conversion-report-*.csv'))
check('GUI writes CSV for every queued input',len(reports)==1 and len(list(csv.DictReader(reports[0].open(encoding='utf-8-sig'))))==45)
check('report button enabled after completed batch',ui('enabled',111)=='1')
ui('cmd',109);wait(done,30)
check('repeat batch reuses outputs instead of overwriting','0 written, 44 reused, 1 errors' in ui('get',116))
check('GUI creates separate second report',len(list(out.glob('conversion-report-*.csv')))==2)
ui('cmd',106);wait(lambda:ui('count',112)=='0')
check('Clear queue does not delete converted files',len(list(out.glob('*.ptx')))==44)
ui('check',107,1);queue(src)
check('recursive checkbox adds the nested file',int(ui('count',112))==46)
ui('cmd',106);wait(lambda:ui('count',112)=='0')
ui('cmd',105);wait(lambda:bool(ui('dump',cls='#32770',allow=True)))
check('Add files uses the real multi-select file dialog','Open' in ui('dump',cls='#32770'))
# Navigate first, then use quoted leaf names (the standard common-dialog form).
ui('file',win(src)+'\\',cls='#32770')
ui('file','"01_brick.png" "02_brick.png"',cls='#32770');wait(lambda:ui('count',112)=='2')
check('multi-select dialog adds both files in one action',ui('count',112)=='2')
ui('cmd',106);wait(lambda:ui('count',112)=='0');queue(a.work/'cancel-input')
ui('set',103,win(a.work/'cancel-output'));ui('cmd',109)
wait(lambda:ui('enabled',109)=='0')
# Small source tiles can finish before two cross-process control reads. Check
# the locking contract on the deliberately slow batch, while it is still busy.
check('queue mutation disabled while worker is running',ui('enabled',105)=='0' and ui('enabled',106)=='0')
ui('cmd',110);wait(done,30)
cancel_status=ui('get',116)
check('Cancel is responsive at a file boundary',cancel_status.startswith('Cancelled:') and 'cancelled' in cancel_status)
cr=list((a.work/'cancel-output').glob('*.csv'))
rr=list(csv.DictReader(cr[0].open(encoding='utf-8-sig'))) if cr else []
check('cancelled queue gets a complete per-file report',len(rr)==24 and any(r['status']=='Cancelled' for r in rr))
check('no half-written PTX files after cancellation',all(p.stat().st_size==16392 for p in (a.work/'cancel-output').glob('*.ptx')))
check('input images remain unchanged',all(hashlib.sha256(p.read_bytes()).hexdigest()==h for p,h in before.items()))
ui('cmd',109);wait(lambda:ui('enabled',109)=='0');ui('close')
wait(lambda:subprocess.run([runner,str(a.ui),'PanelkaTextureTool','dump'],env=env,capture_output=True).returncode==3,30)
check('Close during conversion safely joins worker and exits',True)
summary={'kind':'real EXE GUI under Wine/Xvfb, not native Windows acceptance','checks':checks,'passed':sum(c['pass'] for c in checks),'failed':sum(not c['pass'] for c in checks)}
a.results.write_text(json.dumps(summary,indent=2)+'\n')
print(json.dumps({k:v for k,v in summary.items() if k!='checks'},indent=2))
raise SystemExit(bool(summary['failed']))
