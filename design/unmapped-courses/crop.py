import sys;from PIL import Image,ImageDraw,ImageFont
im=Image.open('photo.png');f=ImageFont.truetype('arial.ttf',20)
for n,x,y,w,h in (('a',300,280,950,1280),('b',950,280,1150,1280),('c',350,1380,1000,1150),('d',1250,1480,950,950),('e',650,2150,1250,780),('g',1500,2100,1000,800)):
    c=im.crop((x,y,x+w,y+h)); k=1400/max(w,h); c=c.resize((int(w*k),int(h*k)),3); d=ImageDraw.Draw(c)
    for v in range((x//100+1)*100,x+w,100): d.line([((v-x)*k,0),((v-x)*k,c.height)],fill=(255,255,255,90),width=1); d.text(((v-x)*k+2,1),str(v),fill='yellow',font=f)
    for v in range((y//100+1)*100,y+h,100): d.line([(0,(v-y)*k),(c.width,(v-y)*k)],fill='white',width=1); d.text((2,(v-y)*k),str(v),fill='yellow',font=f)
    c.save(f'c_{n}.jpg',quality=88)
