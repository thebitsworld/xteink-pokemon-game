#!/usr/bin/env python3
"""Drive a reader running a test build (-DCROSSINK_SERIAL_INPUT=1) over ONE serial connection and keep its whole log.

  serial_session.py OUTDIR "tap:340,390;wait:5000;shot:book;key:BACK;cmd:HEAP"
Steps: tap:X,Y  swipe:X1,Y1,X2,Y2  key:NAME[:ms]  wait:ms  shot:NAME (OUTDIR/NAME.png)  cmd:TEXT (sends CMD:TEXT).
Everything received goes to OUTDIR/log.txt. Port: PORT, default /dev/ttyACM0. The first open after the reader stood still
for long can fail with "Protocol error": press Power on it and run again.
"""
import sys,time,os,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from serial_screenshot import open_port,write_png
out=sys.argv[1]; os.makedirs(out,exist_ok=True)
# Native frame buffer size by its byte count; PANEL=WxH overrides.
PANELS={103968:(1216,684),48000:(800,480),52272:(792,528)}
l=open_port(os.environ.get('PORT','/dev/ttyACM0')); l.timeout=0.05
log=open(out+'/log.txt','ab'); t0=time.time()
def pump(s,until=None):
    e=time.time()+s; b=b''
    while time.time()<e:
        d=l.read(65536)
        if d: b+=d; log.write(d)
        if until and until in b: break
    return b
def shot(name):
    l.write(b'CMD:SCREENSHOT\n'); l.flush(); b=b''; e=time.time()+20
    while time.time()<e:
        b+=l.read(65536); m=re.search(rb'SCREENSHOT_START:(\d+)\r?\n',b)
        if m and len(b)-m.end()>=int(m[1]): break
    else: print('shot failed',name,len(b)); return
    n=int(m[1]); buf=b[m.end():m.end()+n]; log.write(b[:m.start()]+b[m.end()+n:])
    size=tuple(map(int,os.environ['PANEL'].split('x'))) if 'PANEL' in os.environ else PANELS.get(n)
    if not size: print('shot: no panel size for',n,'bytes'); return
    W,H=size; st=(W+7)//8
    px=[[255 if buf[y*st+(x>>3)]>>(7-(x&7))&1 else 0 for x in range(W)] for y in range(H)]
    rows=[[px[H-1-x][y] for x in range(H)] for y in range(W)]
    write_png(f'{out}/{name}.png',H,W,rows)
for s in filter(None,(x.strip() for x in sys.argv[2].split(';'))):
    k,_,v=s.partition(':')
    log.write(f'\n### {time.time()-t0:.2f} {s}\n'.encode())
    if k=='wait': pump(int(v)/1000)
    elif k=='shot': shot(v)
    else:
        c={'tap':'CMD:TAP:'+v,'swipe':'CMD:SWIPE:'+v,'key':'CMD:KEY:'+v,'cmd':'CMD:'+v}[k]
        l.write((c+'\n').encode()); l.flush(); r=pump(2,b'KEY_OK' if k!='cmd' else None)
        if k!='cmd' and b'KEY_OK' not in r: print('no KEY_OK',s)
        if k=='cmd': print(r.decode('utf8','replace')[-700:])
log.close(); l.close()
