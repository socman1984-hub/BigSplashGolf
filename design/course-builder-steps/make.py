# Builds mockup.html (one file, pictures inside) from the game's own screenshots
import base64, io
from PIL import Image
def uri(im,q=78):
    b=io.BytesIO(); im.convert("RGB").save(b,"JPEG",quality=q); return "data:image/jpeg;base64,"+base64.b64encode(b.getvalue()).decode()
pics={"MAP":uri(Image.open("map.jpg")),"NAV":uri(Image.open("nav.jpg"),88),
 "OHIO":uri(Image.open("ohio.jpg").crop((40,160,1426,940))),"BIG":uri(Image.open("big.jpg").crop((612,127,1308,978)),84)}
t=open("template.html",encoding="utf8").read()
for k,v in pics.items(): t=t.replace("@@"+k+"@@",v)
open("mockup.html","w",encoding="utf8").write(t); print(len(t))
