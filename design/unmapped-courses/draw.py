import json;from PIL import Image,ImageDraw,ImageFont
im=Image.open('photo.png').convert('RGB');w,h=im.size;d=json.load(open('traced.json'));D=ImageDraw.Draw(im,'RGBA');q=lambda p:(p[0]/.4+w/2,h/2-p[1]/.4)
C=dict(fairway=(120,255,120),green=(255,255,0),tee=(80,200,255),bunker=(255,120,40))
for k,c in C.items():
    for f in d['features'][k]: P=[q(p) for p in f['pts']]; D.polygon(P,fill=c+(70,)); D.line(P+P[:1],fill=c+(255,),width=5)
F=ImageFont.truetype('arialbd.ttf',52)
for o in d['holes']: L=[q(p) for p in o['line']]; D.line(L,fill=(255,255,255,200),width=5); x,y=L[0]; D.ellipse((x-34,y-34,x+34,y+34),fill=(0,0,0,220)); D.text((x,y),str(o['number']),fill='white',font=F,anchor='mm')
im.crop((200,200,2500,2950)).resize((1338,1600),3).save('traced.jpg',quality=90)
