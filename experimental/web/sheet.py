import sys
from PIL import Image
fs=sys.argv[2:]; ims=[Image.open(f).convert("RGB").resize((640,360)) for f in fs]
c=2 if len(ims)<=4 else 3; r=(len(ims)+c-1)//c
s=Image.new("RGB",(640*c,360*r))
for i,m in enumerate(ims): s.paste(m,(640*(i%c),360*(i//c)))
s.save(sys.argv[1])
