"""Original code-drawn temporary mark. Not the milestone E branding decision."""
from pathlib import Path
from PIL import Image, ImageDraw
import io, struct
root=Path(__file__).resolve().parents[1]/'assets'
svg='''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><rect x="8" y="8" width="240" height="240" rx="56" fill="#080d1f"/><ellipse cx="128" cy="128" rx="92" ry="46" transform="rotate(-30 128 128)" fill="none" stroke="#a88bff" stroke-width="12"/><path d="M128 43L146 109L208 128L146 147L128 213L109 147L48 128L109 109Z" fill="#eef2ff"/><circle cx="203" cy="80" r="15" fill="#62d9ed"/></svg>'''
(root/'Hoshizora_Development_Icon.svg').write_text(svg,encoding='utf-8')
images=[]
for size in [16,24,32,48,64,128,256]:
    ss=4; im=Image.new('RGBA',(256*ss,256*ss)); d=ImageDraw.Draw(im)
    def box(b):return tuple(int(v*ss) for v in b)
    d.rounded_rectangle(box((8,8,248,248)),radius=56*ss,fill='#080d1f')
    orbit=Image.new('RGBA',im.size);od=ImageDraw.Draw(orbit);od.ellipse(box((36,82,220,174)),outline='#a88bff',width=12*ss)
    im.alpha_composite(orbit.rotate(30,resample=Image.Resampling.BICUBIC));d=ImageDraw.Draw(im)
    points=[(128,43),(146,109),(208,128),(146,147),(128,213),(109,147),(48,128),(109,109)]
    d.polygon([(x*ss,y*ss) for x,y in points],fill='#eef2ff');d.ellipse(box((188,65,218,95)),fill='#62d9ed')
    im=im.resize((size,size),Image.Resampling.LANCZOS);im.save(root/f'Hoshizora-Development-{size}.png')
    b=io.BytesIO();im.save(b,format='PNG');images.append((size,b.getvalue()))
offset=6+16*len(images); directory=[];payload=[]
for size,b in images:
    directory.append(struct.pack('<BBBBHHII',0 if size==256 else size,0 if size==256 else size,0,0,1,32,len(b),offset));payload.append(b);offset+=len(b)
(root/'Hoshizora.ico').write_bytes(struct.pack('<HHH',0,1,len(images))+b''.join(directory)+b''.join(payload))
print('Temporary development ICO: 7 real PNG entries (16..256). Official branding NOT APPROVED.')
