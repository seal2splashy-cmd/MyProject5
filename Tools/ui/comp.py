from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageEnhance
import numpy as np, cv2, json
F='/usr/share/fonts/truetype/google-fonts/ofl/crimsontext/CrimsonText-'
font=lambda s,k='Regular': ImageFont.truetype(F+k+'.ttf',s)
BONE=(226,212,188); DIM=(168,150,130)
def text(im,xy,t,f,c=BONE,a='la',sh=2):
    s=Image.new('RGBA',im.size,(0,0,0,0)); d=ImageDraw.Draw(s); d.text(xy,t,font=f,fill=(0,0,0,235),anchor=a); s=s.filter(ImageFilter.GaussianBlur(sh+2)); im.alpha_composite(s); im.alpha_composite(s); ImageDraw.Draw(im).text(xy,t,font=f,fill=c+(255,),anchor=a)
# ---- skill tree
t=Image.open('tree.png'); bg=Image.new('RGBA',t.size,(8,4,4,255)); bg.alpha_composite(t.convert('RGBA')); im=bg
a=np.asarray(im).astype(np.float32); yy,xx=np.mgrid[0:1080,0:1920]; v=np.clip(1.15-((xx-960)/1250.)**2-((yy-600)/900.)**2,.35,1); a[...,:3]*=v[...,None]; im=Image.fromarray(a.clip(0,255).astype(np.uint8),'RGBA')
J=json.load(open('tree.json')); px=lambda x,y:(int(960+x*120),int(540-y*120))
N={'ecto':[('Myelin','brief slow motion'),('Rhodopsin','see in the dark'),('PIEZO2','feel footsteps through walls'),('SCN9A block','pain stops reaching you')],
   'meso':[('MSTN knockout','tear things faster'),('LRP5','bones barely break'),('ACTN3','sprint and leap'),('Ossification','regrow an arm as bone')],
   'endo':[('HGF','lost limbs regrow faster'),('Trypsin','digest flesh to heal'),('CYP450','shrug off poison and gas'),('Surfactant','hold your breath')]}
for k,L in N.items():
    for i,((nm,ds),p) in enumerate(zip(L,J['nodes'][k])):
        x,y=px(*p); st=0 if i<J['owned'][k] else 1 if i==J['owned'][k] else 2; c=BONE if st<2 else (150,134,120); c2=(186,166,142) if st<2 else (134,118,104)
        side=1 if k!='ecto' else 1
        x0=x+side*78; ImageDraw.Draw(im).line([(x+66,y),(x+92,y)],fill=c2+(255,),width=2)
        text(im,(x+102,y-32),nm,font(36,'SemiBold'),c); text(im,(x+102,y+4),ds,font(25,'Italic'),c2)
for (x,y,h,s) in ((330,62,'Ectoderm','syringe: Noggin'),(960,62,'Mesoderm','syringe: BMP4'),(1585,62,'Endoderm','syringe: Activin A')): text(im,(x,y),h,font(46,'SemiBold'),BONE,'mm'); text(im,(x,y+38),s,font(25,'Italic'),(186,166,142),'mm')
text(im,(60,1000),'2 Noggin    1 BMP4    0 Activin A',font(30),BONE,'lm'); text(im,(1860,1000),'Hold E to inject      Esc to close',font(30),BONE,'rm')
im.convert('RGB').save('concept_skill_tree.png')
# ---- in game
g=cv2.imread('/mnt/user-data/uploads/MyProject5/Saved/dev/caps/melee_hook2_04.png'); m=np.zeros(g.shape[:2],np.uint8)
for x0,y0,x1,y1 in ((36,476,286,522),(692,470,802,496),(384,226,432,246),(486,234,540,262)): m[y0:y1,x0:x1]=255
g=cv2.inpaint(g,m,7,cv2.INPAINT_TELEA); g=cv2.resize(g,(1920,1080),interpolation=cv2.INTER_CUBIC)[...,::-1].astype(np.float32)
v=np.clip(1-((xx-1000)/1200.)**2-((yy-620)/900.)**2,.05,1)**1.3; g=g*v[...,None]*.62*np.array([1,.93,.86]); im=Image.fromarray(g.clip(0,255).astype(np.uint8)).convert('RGBA')
vt=Image.open('vit.png').convert('RGBA'); vt=vt.crop(vt.getbbox()); vt=vt.resize((400,int(400*vt.height/vt.width)),Image.LANCZOS); r,gr,b,al=vt.split(); rgb=ImageEnhance.Brightness(Image.merge('RGB',(r,gr,b))).enhance(.60); rgb=ImageEnhance.Contrast(rgb).enhance(1.12); vt=Image.merge('RGBA',(*rgb.split(),al))
sh=Image.new('RGBA',im.size,(0,0,0,0)); sh.paste((0,0,0,255),(58,900),al); sh=sh.filter(ImageFilter.GaussianBlur(12)); im.alpha_composite(sh); im.alpha_composite(vt,(56,898))
text(im,(960,1000),'Hold E to pull the arm off',font(28,'Italic'),(214,198,172),'mm')
text(im,(1860,1012),'Bare hands',font(40,'SemiBold'),BONE,'rs'); text(im,(1862,1040),'2 to swap',font(26,'Italic'),(186,166,142),'rm')
im.convert('RGB').save('concept_in_game.png')
