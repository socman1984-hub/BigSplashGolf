import json;from PIL import Image,ImageDraw,ImageFont
m=json.load(open('photo.json'));im=Image.frombytes('RGB',(m['w'],m['h']),open('photo.rgb','rb').read());im.save('photo.png')
B=m['B'];d=ImageDraw.Draw(im)
XY=lambda p:((p['lon']-B['minLon'])/(B['maxLon']-B['minLon'])*m['w'],(B['maxLat']-p['lat'])/(B['maxLat']-B['minLat'])*m['h'])
d.line([XY(p) for p in json.load(open('osm.json'))['elements'][0]['geometry']],fill=(255,255,0),width=6)
f=ImageFont.truetype('arial.ttf',34)
for k in range(0,max(m['w'],m['h']),250):
    d.line([(k,0),(k,m['h'])],fill=(255,255,255),width=1);d.line([(0,k),(m['w'],k)],fill=(255,255,255),width=1);d.text((k+4,2),str(k),fill='white',font=f);d.text((2,k+2),str(k),fill='white',font=f)
im.thumbnail((1700,1700));im.save('over.jpg',quality=90)
