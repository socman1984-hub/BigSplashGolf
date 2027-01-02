import sys
from pathlib import Path
from PIL import Image
D=sys.argv[1]; P=(Path.home()/'Documents/OpenTeeGolf/Course photos/The Golf Club at Stonelick Hills/Clubhouse').as_posix()+'/'
for n,f,box in (('1','9IslandArial_750x500.jpg',(110,95,400,215)),('2','Stonelick_Hills_0083alt.jpg',(55,28,635,228)),('3','clubhouse2.jpg',(45,45,546,210))):
    a=Image.open(P+f).convert('RGB'); b=Image.open(f'{D}/p{n}r.png').convert('RGB'); k=b.width/a.width; s=1400/(box[2]-box[0]); sz=(1400,int((box[3]-box[1])*s))
    o=Image.new('RGB',(1400,sz[1]*2+6)); o.paste(a.crop(box).resize(sz,Image.LANCZOS),(0,0)); o.paste(b.crop([int(v*k) for v in box]).resize(sz,Image.LANCZOS),(0,sz[1]+6)); o.save(f'{D}/cmp{n}.png')
