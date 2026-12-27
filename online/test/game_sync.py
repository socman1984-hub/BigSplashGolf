# Two copies of the game (their own Saved_Sync* folders, deleted and made again) against the backup server on
# this PC: python online/test/game_sync.py. Needs npm install in online/, and the editor build of the game.
import base64, glob, tempfile, json, os, re, subprocess, sys, time, shutil, urllib.request, hashlib, datetime, zlib
R=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); G=R+r'\unreal\OpenTeeGolf'
ED=r'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
PORT=os.environ.get('BACKUP_TEST_PORT','8791')   # (another for each, to run these tests at the same time)
S=os.path.join(tempfile.gettempdir(),'bigsplash-synctest'+PORT); os.makedirs(S,exist_ok=True); U='http://127.0.0.1:'+PORT
def saved(x): return f'{G}\\Saved_Sync{x}'
def server(on, state=[None]):
    if on:
        st=S+r'\syncstate'
        if state[0] is None: shutil.rmtree(st,ignore_errors=True)
        W=R+r'\online\node_modules\wrangler\bin\wrangler.js'
        env=dict(os.environ,CI='1')
        # (the live server's own set-up, but for its limits: every game here has the same address)
        c=re.sub(r'"limit": \d+','"limit": 5000',open(R+r'\online\wrangler.jsonc',encoding='utf-8').read()).replace('"src/worker.js"','"../src/worker.js"').replace('"migrations"','"../migrations"')
        C=R+r'\online\.wrangler\game-tests.jsonc'; os.makedirs(os.path.dirname(C),exist_ok=True); open(C,'w',encoding='utf-8').write(c)
        subprocess.run(['node',W,'d1','migrations','apply','DB','--config',C,'--local','--persist-to',st],cwd=R+r'\online',capture_output=True,env=env,check=True)
        state[0]=subprocess.Popen(['node',W,'dev','--config',C,'--local','--ip','127.0.0.1','--port',PORT,'--infer-origin-from-routes=false','--persist-to',st],cwd=R+r'\online',stdout=open(S+r'\wrangler.log','a'),stderr=subprocess.STDOUT,env=env)
        for _ in range(60):
            try: urllib.request.urlopen(U+'/v1/health',timeout=2); return
            except Exception: time.sleep(.5)
        raise SystemExit('server did not start')
    subprocess.run(['taskkill','/pid',str(state[0].pid),'/t','/f'],capture_output=True)
def game(x,name,cmds,extra=(),shots=False,secs=200):
    log=f'{S}\\sync_{name}.log'
    if os.path.exists(log): os.remove(log)
    a=[ED,G+r'\OpenTeeGolf.uproject','-game',f'-saveddirsuffix=Sync{x}','-onlinebackup='+U,'-addons=backup,games,online','-unattended','-nocrashreports','-nosplash','-nosound','-noupdate','-nocards',f'-abslog={log}',]
    a+=['-RenderOffscreen','-windowed','-ResX=1600','-ResY=900'] if shots else ['-nullrhi']
    line=subprocess.list2cmdline(a+list(extra))+' -execat="'+'|'.join(cmds)+'"'
    p=subprocess.Popen(line,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    try: p.wait(secs)
    except subprocess.TimeoutExpired: subprocess.run(['taskkill','/pid',str(p.pid),'/t','/f'],capture_output=True); print(name,'TIMED OUT')
    t=open(log,encoding='utf-8-sig',errors='replace').read()
    out=[l for l in t.splitlines() if 'LogOTGBackup' in l or 'Fatal' in l or 'Assertion' in l or 'Press "' in l]
    print(f'--- {name}'); [print('  ',re.sub(r'^\[.*?\]\[.*?\]','',l)[:900]) for l in out]
    return t
# (the lock as test/lock.js has it, apart from the game's own)
def locks(*jobs): return json.loads(subprocess.run(['node',R+r'\online\test\lock.js'],input=json.dumps(jobs),capture_output=True,text=True,check=True).stdout)
def req(m,p,code=None,body=None):
    h={'Authorization':'Bearer '+locks({'do':'token','code':code})[0]} if code else {}
    return json.load(urllib.request.urlopen(urllib.request.Request(U+p,method=m,data=json.dumps(body).encode() if body is not None else None,headers=h),timeout=20))
# Everything an account has online, opened with nothing but its code: its data as the game had it, in base64
def online(code):
    out={}; s=0; key=locks({'do':'key','code':code,'box':req('GET','/v1/account',code)['box']})[0]
    while True:
        r=req('GET',f'/v1/changes?since={s}',code); s=r['next']
        for i in r['items']: out[i['kind']+'/'+i['key']]=i
        if not r['more']: break
    ids=[k for k,v in out.items() if v['kind']!='bag' and 'data' in v]
    for k,d in zip(ids,locks(*[{'do':'unlock','key':key,'id':k,'data':out[k]['data']} for k in ids])): out[k]['data']=d
    # (a round's name is inside it, a course's place on the map too: they go by those here)
    for k in ids:
        v=out[k]; b=base64.b64decode(v['data'])
        if v['kind']=='round': n=int.from_bytes(b[:2],'little'); v['key']=b[2:2+n].decode(); v['data']=base64.b64encode(b[2+n:]).decode()
        elif v['kind']=='course': g=json.loads(zlib.decompress(b[4:]))['course']['GolfSimBuilder']; v['key']=f"{g['osmType']}/{g['osmId']}"
        else: continue
        out[v['kind']+'/'+v['key']]=out.pop(k)
    return out
# Every byte the server on this PC keeps, for words that shouldn't be in it: which of them are
def kept(words):
    found=set(); n=0
    for f in glob.glob(S+r'\syncstate\**\*',recursive=True):
        if not os.path.isfile(f): continue
        b=open(f,'rb').read(); n+=len(b); low=b.lower()
        found|={w for w in words if w.lower().encode() in low or w.lower().encode('utf-16-le') in low or any(base64.b64encode(b' '*k+w.encode())[4 if k else 0:-4] in b for k in range(3) if len(w)>8)}
    return n,found
def state(x): return json.load(open(saved(x)+r'\OpenTeeGolf\online.json',encoding='utf-8-sig'))
def players(x): return json.load(open(saved(x)+r'\OpenTeeGolf\players.json',encoding='utf-8-sig'))['players']
def write(x,ps): json.dump({'players':ps},open(saved(x)+r'\OpenTeeGolf\players.json','w'))
def rounds(x):
    d=saved(x)+r'\History'
    return {f:hashlib.sha1(open(d+'\\'+f,'rb').read()).hexdigest() for f in os.listdir(d) if f.endswith('.otground')}
def games(x): return [g['when']+g['title'] for g in json.load(open(saved(x)+r'\History\games.json',encoding='utf-8-sig'))['games']]
bad=[]
def check(what,ok,why=''):
    print(('PASS ' if ok else 'FAIL ')+what,'' if ok else why); 
    if not ok: bad.append(what)
def P(id,name,h): return {'id':id,'name':name,'colour':{'r':.9,'g':.2,'b':.1,'a':1},'handicap':h,'bLeftHanded':False,'tee':'','rounds':[]}

def main():
    for x in 'AB': shutil.rmtree(saved(x),ignore_errors=True); os.makedirs(saved(x)+r'\OpenTeeGolf')
    write('A',[P('id-1-a','Samwisetest',10),P('id-2-a','Alexandratest',4)]); write('B',[P('id-1-b','samwisetest ',22),P('id-3-b','Joannatest',30)])
    server(True)
    try:
        B='OTG.Backup '
        game('A','a1',['3:'+B+'rounds Majestic','4:'+B+'game LongA','4.5:'+B+'bag DR,I7,PT','5:'+B+'start','17:'+B+'status','18:quit'])
        sa=state('A'); check('A: code kept',len(sa['code'])==20); n=len(rounds('A'))
        check('A: all sent',n==16 and sum(k.startswith('round/') for k in sa['items'])==16 and all(v['hash'] for v in sa['items'].values()),(n,len(sa['items'])))
        code='-'.join(re.findall('.{5}',sa['code'])).lower()
        up=online(sa['code']); check('A: online opens with the code alone, each as it was here',sum(hashlib.sha1(base64.b64decode(up['round/'+f]['data'])).hexdigest()==h for f,h in rounds('A').items())==16 and json.loads(base64.b64decode(up['player/id-1-a']['data']))['name']=='Samwisetest')
        game('B','b1',['3:'+B+'rounds Pines','4:'+B+'game LongB','5:'+B+'join '+code,'14:'+B+'status','15:'+B+'same','27:'+B+'status','28:quit'])
        pb={p['id']:p for p in players('B')}
        check('B: Sam is one person, with A\'s id',set(pb)=={'id-1-a','id-2-a','id-3-b'} and pb['id-1-a']['handicap']==10,list(pb))
        check('B: both PCs\' rounds',len(rounds('B'))==32,len(rounds('B'))); check('B: both games',len(games('B'))==2)
        ini=open(saved('B')+r'\Config\WindowsEditor\GameUserSettings.ini',encoding='utf-8-sig',errors='replace').read() if os.path.exists(saved('B')+r'\Config\WindowsEditor\GameUserSettings.ini') else ''
        check('B: A\'s bag',re.search('all=DR,I7,PT',ini) is not None,'ini '+str(len(ini)))
        # B, offline from A: a round deleted, one more played by Sam, Jo removed is left alone
        game('B','b2',['8:'+B+'deleteround','9:'+B+'played Samwisetest Pines','10:'+B+'sync','18:'+B+'status','19:quit'])
        ps=players('A'); sam=[p for p in ps if p['id']=='id-1-a'][0]
        ps_round=json.loads(json.dumps(players('B')))
        r=[p for p in ps_round if p['id']=='id-1-a'][0]['rounds'][0]; mine=dict(r,course='Played on A',at=r['at'].replace('2026','2025',1)); sam['rounds'].append(mine); sam['handicap']=9
        write('A',ps)
        lost=sorted(rounds('A'))[-1]; os.remove(saved('A')+'\\History\\'+lost)
        game('A','a2',['14:'+B+'status','15:'+B+'sync','22:'+B+'status','23:quit'])
        check('A: the lost file is back',lost in rounds('A'))
        game('B','b3',['14:'+B+'status','15:quit'])
        ra,rb=rounds('A'),rounds('B')
        check('same rounds, byte for byte',ra==rb and len(ra)==31,(len(ra),len(rb),len(set(ra)^set(rb))))
        a={p['id']:p for p in players('A')}; b={p['id']:p for p in players('B')}
        check('same players',a==b,(a,b)); check('Sam has both rounds and the newer handicap',len(a['id-1-a']['rounds'])==2 and a['id-1-a']['handicap']==9,a['id-1-a'])
        check('same games',sorted(games('A'))==sorted(games('B')) and len(games('A'))==2)
        before=(rounds('B'),players('B'))
        server(False)
        t=game('B','b4_offline',['12:'+B+'status','13:quit'])
        check('no server: says so, nothing lost',"Couldn't reach" in t and (rounds('B'),players('B'))==before)
        code=state('A')['code']; n,found=kept(['Samwisetest','Alexandratest','Joannatest',code,'-'.join(re.findall('.{5}',code)),state('A')['key']])
        check('the database: no name, code or key in it',n>50000 and not found,(n,found))
        check('the database: what should be there is',kept(['id-1-a','DR,I7,PT'])[1]=={'id-1-a','DR,I7,PT'})
        server(True)
        game('A','a3',['8:'+B+'newcode','10:'+B+'status','11:'+B+'wipe','13:'+B+'status','14:quit'])
        check('A: wiped, all still here',not os.path.exists(saved('A')+r'\OpenTeeGolf\online.json') and rounds('A')==ra)
        t=game('B','b5',['12:'+B+'status','13:quit'])
        check('B: told its code is no good, all still here',"sync code doesn't work" in t and (rounds('B'),players('B'))==before)
    finally: server(False)
    print('FAILED: '+', '.join(bad) if bad else 'ALL PASSED')
if __name__=='__main__': main()
