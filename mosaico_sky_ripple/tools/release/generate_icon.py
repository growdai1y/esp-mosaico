"""Render the original Sky Ripple vector icon; requires Pillow."""
from pathlib import Path
from PIL import Image, ImageDraw
app=Path(__file__).resolve().parents[2]
scale=8
im=Image.new('RGBA',(64*scale,64*scale),(0,0,0,0))
d=ImageDraw.Draw(im)
def box(coords): return tuple(round(c*scale) for c in coords)
d.rounded_rectangle(box((0,0,64,64)),radius=12*scale,fill='#102442')
d.ellipse(box((29,9,49,29)),fill='#ffe79c')
# Same cubic curves as release/icon.svg, rasterized with supersampling.
for y,color in ((35,'#76dfeb'),(44,'#40adc5'),(53,'#297a9e')):
    points=[]
    for i in range(81):
        t=i/80;u=1-t
        x=u*u*u*6+3*u*u*t*23+3*u*t*t*41+t*t*t*58
        v=u*u*u*y+3*u*u*t*(y-9)+3*u*t*t*(y+9)+t*t*t*y
        points.append((round(x*scale),round(v*scale)))
    d.line(points,fill=color,width=3*scale)
im.resize((64,64),Image.Resampling.LANCZOS).save(app/'release/media/icon.png')
