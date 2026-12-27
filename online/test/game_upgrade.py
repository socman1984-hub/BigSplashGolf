# A PC that backed up when the server still had rounds and courses by name (before migrations/0003), after the
# server has taken them out: all of it goes online again, once, with no name: python online/test/game_upgrade.py
from game_course import *
import sqlite3
def sql(q):
    for f in glob.glob(S+r'\syncstate\**\*.sqlite',recursive=True):
        d=sqlite3.connect(f)
        if d.execute("SELECT 1 FROM sqlite_master WHERE name='round_results'").fetchone(): r=d.execute(q).fetchall(); d.commit(); d.close(); return r
        d.close()
fresh('U'); maj='Majestic_Springs_Golf_Club'; give('U',maj); server(True)
try:
    play('U','u1',['3:'+B+'rounds Majestic','5:'+B+'start','30:quit']); a=state('U'); code=a['code']; was=online(code); here=rounds('U')
    check('before: all online',len([k for k in was if k.startswith('round/')])==len(here)>0 and 'course/'+key('U',maj) in was,list(was))
    server(False); sql("DELETE FROM round_results"); sql("DELETE FROM items WHERE kind IN ('round','course')"); server(True)
    check('taken out',not any(k.startswith(('round/','course/')) for k in online(code)))
    a.pop('format'); json.dump(a,open(saved('U')+r'\OpenTeeGolf\online.json','w',encoding='utf-8'))
    play('U','u2',['30:'+B+'courses','31:quit']); now=online(code)
    check('after: every round and course again, byte for byte',{k:v['data'] for k,v in now.items() if k[0] in 'rc'}=={k:v['data'] for k,v in was.items() if k[0] in 'rc'},(len(was),len(now)))
    check('nothing lost here',rounds('U')==here and len(players('U'))==1 and os.path.exists(gam('U',maj,'play.json')) and state('U')['format']==2)
    r=sql('SELECT COUNT(*) FROM round_results')[0][0]; check('a result for each round and player',r>=len(here),r)
    rev=max(v['rev'] for v in now.values()); play('U','u3',['20:quit']); check('and only once',max(v['rev'] for v in online(code).values())==rev)
    server(False); n,f=kept(['Majestic Springs',maj,key('U',maj)]); check('the database: no name',not f,f); server(True)
finally: server(False)
print('FAILED: '+', '.join(bad) if bad else 'ALL PASSED')
