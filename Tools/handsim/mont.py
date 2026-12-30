import os
HERE = os.path.dirname(os.path.abspath(__file__))
import sys
from PIL import Image
tag=sys.argv[1]; vs=sys.argv[2:] or ['eye','right','left','below']
ims=[Image.open(fHERE + '/{tag}_{v}.png').convert('RGB').resize((600,420)) for v in vs]
S=Image.new('RGB',(1200,840))
for i,im in enumerate(ims): S.paste(im,((i%2)*600,(i//2)*420))
S.save(fHERE + '/{tag}_all.jpg',quality=85)
