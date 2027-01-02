import json;from PIL import Image,ImageDraw,ImageFont
im=Image.open('photo.png').convert('RGB');D=ImageDraw.Draw(im,'RGBA');L=json.load(open('snapped.json'));C=dict(fairway=(255,60,220),green=(255,255,0),tee=(80,210,255),bunker=(255,120,40))
c=lambda P:(sum(p[0] for p in P)/len(P),sum(p[1] for p in P)/len(P))
for h in L:
    for k in C:
        for s in ([h[k]] if k=='green' else h[k]):
            P=[tuple(p) for p in s['pts']]; D.line(P+P[:1],fill=C[k],width=3)
            for p in s['hidden']: D.ellipse((p[0]-3,p[1]-3,p[0]+3,p[1]+3),fill=(255,0,0,160))
F=ImageFont.truetype('arialbd.ttf',34)
for h in L:
    x,y=c(h['tee'][0]['pts']); D.ellipse((x-24,y-24,x+24,y+24),fill=(0,0,0,200)); D.text((x,y),str(h['number']),fill='white',font=F,anchor='mm')
im.save('mapped.png'); im.crop((280,260,1450,1760)).save('m1.jpg',quality=85); im.crop((1150,260,2450,1800)).save('m2.jpg',quality=85); im.crop((650,1850,2450,2900)).save('m3.jpg',quality=85)
