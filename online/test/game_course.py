# Courses in the online backup: two copies of the game, each with its own folders of courses (copies of the design
# files of the courses built on this PC, which are only read), against the server on this PC:
# python online/test/game_course.py. Nothing is downloaded or built; "real <course id>" builds that one for real.
# (BACKUP_TEST_ARGS=-ClassicMenus: photographed in the Classic menus)
import sys; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from game_sync import *
import gzip, zlib
T=S+r'\courses'; SRC=R+r'\courses'; GAMES=os.path.expanduser(r'~\Documents\OpenTeeGolf\Courses')
DESIGN='grass turf trees_design structures ground_edits rough_edits water_design bridges biomes flyover'.split()
src=lambda x,c='',f='': os.path.join(T,x+'src',c,f); gam=lambda x,c='',f='': os.path.join(T,x+'games',c,f)
def give(x,c):
    os.makedirs(src(x,c)); os.makedirs(gam(x,c))
    for k in ('course','real'): shutil.copy2(f'{SRC}\\{c}\\{c}.{k}.json',src(x,c))
    for f in ['play','course','holes']+DESIGN:
        if os.path.exists(f'{GAMES}\\{c}\\{f}.json'): shutil.copy2(f'{GAMES}\\{c}\\{f}.json',gam(x,c))
def load(p): return json.load(open(p,encoding='utf-8-sig'))
def dump(p,j): json.dump(j,open(p,'w',encoding='utf-8'),ensure_ascii=False)
def key(x,c): b=load(src(x,c,c+'.course.json'))['GolfSimBuilder']; return f"{b['osmType']}/{b['osmId']}"
def play(x,name,cmds,extra=(),**k): return game(x,name,cmds,['-coursesources='+src(x)[:-1],'-courses='+gam(x)[:-1],*os.environ.get('BACKUP_TEST_ARGS','').split(),*extra],**k)
def says(t):   # the last list of states in a log
    out={}
    for l in t.splitlines():
        m=re.search(r'backuptest: course (\S+) (\S+) ',l)
        if m: out[m[1]]=m[2]
    return out
def there(code):
    o={}
    for k,v in online(code).items():
        if v['kind']=='course' and 'data' in v: b=base64.b64decode(v['data']); raw=zlib.decompress(b[4:]); assert int.from_bytes(b[:4],'little')==len(raw); o[v['key']]=json.loads(raw)
    return o
B='OTG.Backup '; M='OTG.Menu.'
def fresh(*xs):
    shutil.rmtree(T,ignore_errors=True)
    for x in xs: shutil.rmtree(saved(x),ignore_errors=True); os.makedirs(saved(x)+r'\OpenTeeGolf'); write(x,[P('p-'+x,'Player'+x,5)]); os.makedirs(src(x)); os.makedirs(gam(x))

def main():
    fresh('J','K')
    have=[c for c in os.listdir(SRC) if os.path.exists(f'{SRC}\\{c}\\{c}.real.json') and os.path.exists(f'{GAMES}\\{c}\\play.json')]
    for c in have: give('J',c)
    lost=[c for c in have if key('J',c).startswith('lost/')]; kept_=[c for c in have if c not in lost]
    maj,nst,cas,mia='Majestic_Springs_Golf_Club','Nstved_Golfklub','Cassel_Hills','Miami_Shores_Golf_Course'
    dump(gam('J',maj,'rough_edits.json'),{'v':1,'grid':{'minX':0,'maxZ':0,'res':1},'cells':[1,2,3]})
    give('K',nst); d=load(src('K',nst,nst+'.course.json')); d['Designer']='Changed on K'; dump(src('K',nst,nst+'.course.json'),d)
    server(True)
    try:
        t=play('J','j1',['3:'+B+'start','40:'+B+'courses','41:quit'])
        code=state('J')['code']; on=there(code); st=says(t)
        check('J: every course sent but those from an old photo',set(on)=={key('J',c) for c in kept_} and set(st.values())=={'same'} and len(st)==len(kept_),(len(on),len(kept_),st))
        sizes=sorted(len(base64.b64decode(v['data'])) for v in online(code).values() if v['kind']=='course'); print('   bytes each: middle',sizes[len(sizes)//2],'most',sizes[-1],'| the look:',re.findall(r'courses looked at in ([\d.]+) s',t))
        g=on[key('J',maj)]; real=load(src('J',maj,maj+'.real.json')); real.pop('grid'); real.pop('generated',None)
        check('J: a course is all there, but its heights',g['course']==load(src('J',maj,maj+'.course.json')) and g['real']==real and all(g['files'].get(f+'.json')==load(gam('J',maj,f+'.json')) for f in DESIGN if os.path.exists(gam('J',maj,f+'.json'))) and 'rough_edits.json' in g['files'])
        t=play('K','k1',['3:'+B+'join '+code,'20:'+B+'courses','21:'+M+'Page backup','23:OTG.Shot ask','24:'+B+'different','34:'+B+'courses','35:OTG.Shot list','36:quit'],shots=True)
        st=says(t); check('K: they are listed, none built; its own different one waits for an answer',st.get(key('K',nst))=='differs' and [st[k] for k in st if k!=key('K',nst)]==['nothere']*(len(kept_)-1) and os.listdir(src('K'))==[nst],st)
        check('K: its different one was not sent',there(code)[key('K',nst)]['course'].get('Designer')!='Changed on K')
        # the first in the list, by its button. Then as the helper leaves it: theirs, with heights made here
        t=play('K','k2',['8:'+M+'Page backup','10:'+M+'Press Build','12:OTG.Shot building','13:'+M+'Press Use the online one','15:OTG.Shot replace','16:'+M+'Press Cancel','18:'+M+'Press Keep this PC\'s','19:'+M+'Press Yes, replace it','28:'+B+'courses','29:OTG.Shot kept','30:quit'],['-sharedloadtest'],shots=True)
        st=says(t); new=[c for c in os.listdir(src('K')) if c!=nst]
        check('K: Build starts one, and Keep this PC\'s puts K\'s online',len(new)==1 and st.get(key('K',new[0]))=='building' and st.get(key('K',nst))=='same' and there(code)[key('K',nst)]['course']['Designer']=='Changed on K',(new,st))
        c=new[0]; f=src('K',c,c+'.shared.json'); sh=load(f); dump(src('K',c,c+'.real.json'),{**sh['real'],'grid':{'made':'here'},'extra':1}); os.remove(f); shutil.copy2(gam('J',c,'play.json'),gam('K',c)); before=there(code)
        t=play('K','k3',['14:'+B+'courses','15:quit']); st=says(t)
        check('K: once built it is backed up, and not sent back',st.get(key('K',c))=='same' and there(code)==before,st)
        # J: changes that same course, deletes one, and makes one again from the map
        d=load(gam('J',c,'grass.json')) if os.path.exists(gam('J',c,'grass.json')) else {}; d['testmark']=1; dump(gam('J',c,'grass.json'),d)
        shutil.rmtree(src('J',cas)); shutil.rmtree(gam('J',cas)); k_cas=next(k for k in on if on[k]['id']==cas)
        shutil.rmtree(src('J',mia)); shutil.rmtree(gam('J',mia)); k_mia=next(k for k in on if on[k]['id']==mia)
        t=play('J','j2',['14:'+B+'courses','15:quit']); st=says(t); now=there(code)
        check('J: its change is sent; K\'s is offered; one deleted here stays online',now[key('J',c)]['files']['grass.json'].get('testmark')==1 and st.get(key('J',nst))=='newer' and st.get(k_cas)==st.get(k_mia)=='nothere' and k_cas in now and k_mia in now,st)
        give('J',mia); d=load(src('J',mia,mia+'.course.json')); d['Designer']='From the map again'; dump(src('J',mia,mia+'.course.json'),d)
        t=play('J','j3',['25:'+B+'deletecourse '+k_cas,'38:'+B+'courses','39:quit']); st=says(t); now=there(code)
        check('J: one made again doesn\'t go over the one online; one deleted online is gone',st.get(k_mia)=='differs' and now[k_mia]['course'].get('Designer')!='From the map again' and k_cas not in now and k_cas not in st,st)
        t=play('K','k4',['14:'+B+'courses','15:'+M+'Page backup','17:OTG.Shot newer','18:'+B+'download','24:quit'],shots=True); st=says(t)
        check('K: J\'s change is offered, not put in place',st.get(key('K',c))=='newer' and k_cas not in st and 'testmark' not in (load(gam('K',c,'grass.json')) if os.path.exists(gam('K',c,'grass.json')) else {}),st)
        dl=re.findall(r'downloaded to (.+)',t); files=glob.glob(dl[0].strip()+r'\course\*.otgcourse') if dl else []
        check('K: downloaded, they are shared course files',len(files)==len(now) and all(load(f)['format']=='OpenTeeGolf course' for f in files),(dl,len(files)))
        if dl and 'Online backup ' in dl[0]: shutil.rmtree(dl[0].strip())
        server(False)
        n,found=kept(['From the map again','Changed on K','testmark','PlayerJ',code]); names=kept([on[k]['name'] for k in on]+list(on)+[c for c in kept_])[1]
        check('the database: no course\'s name, folder or number on the map',not found and not names,(n,found,names))
        server(True)
    finally: server(False)
    print('FAILED: '+', '.join(bad) if bad else 'ALL PASSED')

# One course built for real on the second PC, from what the first one sent: its map data, heights and photos downloaded
def real(c):
    fresh('Q','R'); give('Q',c); server(True)
    try:
        play('Q','q1',['3:'+B+'start','14:'+B+'courses','15:quit']); code=state('Q')['code']; before=there(code)
        play('R','r1',['3:'+B+'join '+code,'14:'+M+'Page backup','16:'+M+'Press Build','18:'+B+'courses','900:quit'],secs=1000,shots=True)
        t=play('R','r2',['14:'+B+'courses','15:'+M+'Page backup','17:OTG.Shot built','18:quit'],shots=True); st=says(t)
        check('built for real on another PC, backed up, and not sent back',st=={key('Q',c):'same'} and there(code)==before and os.path.exists(gam('R',c,'heightmap.png')),st)
        a,b=load(src('Q',c,c+'.course.json')),load(src('R',c,c+'.course.json')); check('its holes are the same',a['Holes']==b['Holes'] and a['Hazards']==b['Hazards'])
    finally: server(False)
    print('FAILED: '+', '.join(bad) if bad else 'ALL PASSED')
if __name__=='__main__': real(sys.argv[2]) if sys.argv[1:2]==['real'] else main()
