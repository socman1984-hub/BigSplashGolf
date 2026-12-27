# The Online backup page photographed in both menu styles (Saved_SyncM and Saved_SyncC, Screenshots), a changed
# code, and a game with no server (-onlinebackup=none): python online/test/game_page.py
import sys; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from game_sync import *
import threading
for x in 'MCDNE': shutil.rmtree(saved(x),ignore_errors=True); os.makedirs(saved(x)+r'\OpenTeeGolf'); write(x,[P('sam-'+x,'Sam',10),P('al-'+x,'Alex',4)])
B='OTG.Backup '; M='OTG.Menu.'
def look(x,extra):
    game(x,'look'+x,['6:'+M+'Page addons','8:OTG.Shot addons','9:'+M+'Page backup','11:OTG.Shot off','12:'+M+'Press Start backing up','16:OTG.Shot on','17:'+M+'Press Hide it','18:'+M+'Press Delete','20:OTG.Shot confirm','21:'+M+'Press Yes, delete it all','24:OTG.Shot deleted','25:'+B+'join '+other,'29:OTG.Shot asking','30:'+M+'Press Yes, the same person','33:'+B+'status','34:'+B+'download','37:quit'],extra,shots=True)
def rejoin():
    game('D','d1',['3:'+B+'rounds Majestic','4:'+B+'start','14:quit'])
    c=state('D')['code']; new='ZZZZZYYYYYXXXXXWWWWW'; o=locks({'do':'open','code':new,'key':state('D')['key']})[0]; req('POST','/v1/account/code',c,{'token':o['token'],'box':o['box']})
    game('D','d2',['9:'+B+'deleteround','10:'+B+'join '+new,'18:'+B+'status','19:quit'])
    n=0; s=0
    while True:
        r=req('GET',f'/v1/changes?since={s}',new); n+=sum(i['kind']=='round' and not i.get('deleted') for i in r['items']); s=r['next']
        if not r['more']: break
    check('deleted while the code was wrong: stays deleted',n==15 and len(rounds('D'))==15,(n,len(rounds('D'))))
def codes():
    game('E','e1',['3:'+B+'start','9:'+B+'newcode','13:quit'])
    a=state('E'); check('a new code opens what was sent before it',json.loads(base64.b64decode(online(a['code'])['player/sam-E']['data']))['name']=='Sam' and not a.get('nextCode'))
    # (as if its answer had never come: the server has the new one, this PC only knows it asked)
    new='22222333334444455555'; o=locks({'do':'open','code':new,'key':a['key']})[0]; req('POST','/v1/account/code',a['code'],{'token':o['token'],'box':o['box']})
    f=saved('E')+r'\OpenTeeGolf\online.json'; a['nextCode']=new; json.dump(a,open(f,'w'))
    write('E',[P('sam-E','Sam',11),P('al-E','Alex',4)])
    game('E','e2',['12:'+B+'status','13:quit'])
    b=state('E'); check('a new code whose answer was lost: found again, and backing up goes on',b['code']==new and not b.get('nextCode') and json.loads(base64.b64decode(online(new)['player/sam-E']['data']))['handicap']==11,b['code'])
def none():
    log=f'{S}\\sync_none.log'
    p=subprocess.Popen(subprocess.list2cmdline([ED,G+r'\OpenTeeGolf.uproject','-game','-saveddirsuffix=SyncN','-unattended','-nocrashreports','-nosplash','-nosound','-noupdate','-nullrhi','-addons=backup','-onlinebackup=none','-abslog='+log])+' -execat="5:OTG.Menu.Page addons|6:OTG.Menu.Press Online backup|7:OTG.Menu.Page players|8:OTG.Menu.Press Online backup|9:OTG.Backup start|11:quit"',stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    try: p.wait(150)
    except subprocess.TimeoutExpired: p.kill()
    t=open(log,encoding='utf-8-sig',errors='replace').read()
    check('no server set: nothing shows, nothing sent',t.count('Press "Online backup": no such button')==2 and 'backuptest: not on' in t and not os.path.exists(saved('N')+r'\OpenTeeGolf\online.json'),[l for l in t.splitlines() if 'Press' in l or 'backuptest' in l])
server(True)
try:
    other='ABCDEFGHJKMNPQRSTVWX'; o=locks({'do':'open','code':other})[0]; req('POST','/v1/account',None,{'token':o['token'],'box':o['box']})
    d=base64.b64encode(json.dumps(P('sam-online','Sam',7)).encode()).decode()
    req('POST','/v1/push',other,{'items':[{'kind':'player','key':'sam-online','changed':1700000000000,'data':locks({'do':'lock','key':o['key'],'id':'player/sam-online','data':d})[0]}]})
    T=[threading.Thread(target=f,args=a) for f,a in [(look,('M',())),(look,('C',('-ClassicMenus',))),(rejoin,()),(none,()),(codes,())]]
    for t in T: t.start(); time.sleep(3)
    for t in T: t.join()
    for x in 'MC': check('same person linked '+x,sorted(p['id'] for p in players(x))==['al-'+x,'sam-online'],players(x))
finally: server(False)
print('FAILED: '+', '.join(bad) if bad else 'ALL PASSED')
