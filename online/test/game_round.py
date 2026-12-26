# Rounds really played on a course, against the server on this PC: one finished and one left part way, then
# carried on with. Each must reach the server by itself, and nothing be sent while playing.
# python online/test/game_round.py [course id]   (its own Saved_SyncR and Saved_SyncL, deleted and made again)
from game_sync import *
import threading, base64
COURSE=sys.argv[1] if len(sys.argv)>1 else 'Majestic_Springs_Golf_Club'
def req(m,p,code=None):
    return json.load(urllib.request.urlopen(urllib.request.Request(U+p,method=m,headers={'Authorization':'Bearer '+code} if code else {}),timeout=20))
def online(code):
    out={}; s=0
    while True:
        r=req('GET',f'/v1/changes?since={s}',code); s=r['next']
        for i in r['items']: out[i['kind']+'/'+i['key']]=i
        if not r['more']: return out
def fresh(x):
    shutil.rmtree(saved(x),ignore_errors=True); os.makedirs(saved(x)+r'\OpenTeeGolf'); write(x,[P('sam','Sam',10),P('alex','Alex',4)])
    json.dump({'courseId':COURSE,'startHole':1,'holes':9,'picked':['sam','alex'],'weather':'calm'},open(saved(x)+r'\OpenTeeGolf\setup.json','w'))
def holes(t,n):
    # (both players' ball picked up on each hole, then on to the next)
    # (a turn changes hands about 2.5 s after the last)
    c=[]
    for _ in range(n): c+=[f'{t}:OTG.Round.Finish',f'{t+3.5}:OTG.Round.Finish',f'{t+5}:OTG.Round.Continue',f'{t+6.5}:OTG.Round.Continue']; t+=7.5
    return c[:-1],t   # (after the last hole, one more goes back to the menu)
def play(x,name,start,rnd,secs=230):
    t=game(x,name,start,['-noscenery','-roundexec='+'|'.join(rnd)],secs=secs)
    for l in t.splitlines():
        if 'LogOTGHistory: Display: History:' in l or '(roundexec) OTG.Round.Quit' in l: print('  ',name,l[:220])
    return t
def finished():
    fresh('R')
    c,t=holes(12,9)
    log=play('R','round',['4:OTG.Backup start','11:OTG.Menu.Start'],['3:OTG.Round.Continue','5:OTG.Round.TestShot','8:OTG.Round.Continue']+c+[f'{t+12}:OTG.Backup status',f'{t+13}:quit'])
    here=rounds('R'); up=online(state('R')['code'])
    check('finished round: one here, complete, not left',len(here)==1 and '9 holes' in log and 'Round complete' in log,here)
    for f,h in here.items():
        i=up.get('round/'+f); check('finished round: online, byte for byte, while still on the course',bool(i) and hashlib.sha1(base64.b64decode(i['data'])).hexdigest()==h)
    ps={k:json.loads(base64.b64decode(v['data'])) for k,v in up.items() if k.startswith('player/')}
    check('finished round: on both players online',all(len(p['rounds'])==1 for p in ps.values()) and len(ps)==2,ps)
    L=log.splitlines(); a=[n for n,l in enumerate(L) if 'Round on ' in l][0]; b=[n for n,l in enumerate(L) if 'LogOTGHistory' in l and 'written to' in l][0]
    check('nothing sent while playing',not any('Online backup:' in l for l in L[a:b]))
def left():
    fresh('L')
    c,t=holes(8,2)
    log=play('L','left',['4:OTG.Backup start','11:OTG.Menu.Start','140:OTG.Backup status','142:quit'],['3:OTG.Round.Continue']+c+[f'{t+1}:OTG.Round.Quit'])
    code=state('L')['code']; here=rounds('L'); up=online(code)
    same=lambda: all(('round/'+f) in up and hashlib.sha1(base64.b64decode(up['round/'+f]['data'])).hexdigest()==h for f,h in here.items())
    check('left part way: kept here',len(here)==1,here); check('left part way: online once back at the menu',len(here)==1 and same(),list(up))
    c,t=holes(8,7)
    log=play('L','resumed',['11:OTG.Menu.Resume'],['3:OTG.Round.Continue']+c+[f'{t+12}:OTG.Backup status',f'{t+13}:quit'])
    now=rounds('L'); up=online(code); old=here; here=now
    check('carried on with: still one round, longer, and online as here',list(now)==list(old) and now!=old and same() and sum(k.startswith('round/') for k in up)==1,(old,now))
if __name__=='__main__':
    server(True)
    try:
        T=[threading.Thread(target=f) for f in (finished,left)]
        for t in T: t.start(); time.sleep(3)
        for t in T: t.join()
    finally: server(False)
    print('FAILED: '+', '.join(bad) if bad else 'ALL PASSED')
